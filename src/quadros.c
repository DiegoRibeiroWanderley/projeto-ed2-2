#include "quadros.h"
#include "video.h"

#include <stdlib.h>

/* Descobre a maior chave presente na árvore.
 *
 * Como as chaves são 0, 1, 2... sem buracos, a pergunta "a chave k existe?"
 * tem resposta sim até certo ponto e não a partir dele. Portanto dá para
 * achar a fronteira com poucas buscas:
 *   - busca exponencial: testa 1, 2, 4, 8... até a primeira que não existe,
 *     e assim obtém um intervalo [lo, hi] que contém a resposta
 *   - busca binária: divide esse intervalo ao meio até sobrar um elemento
 * No total são cerca de 2*log2(n) chamadas, ou seja, umas 44 para 3,6 milhões
 * de chaves. */
static long ultima_chave(BMais *arv)
{
    if (!bmais_buscar(arv, 0, NULL))
        return -1;   /* árvore vazia */

    long lo = 0, hi = 1;
    while (hi < 0x7fffffffL && bmais_buscar(arv, (int)hi, NULL)) {
        lo = hi;
        hi *= 2;
    }
    if (hi > 0x7fffffffL)
        hi = 0x7fffffffL;

    /* A partir daqui vale sempre que lo existe e hi não existe, logo a
     * resposta é lo quando os dois ficarem vizinhos. */
    while (hi - lo > 1) {
        long meio = lo + (hi - lo) / 2;
        if (bmais_buscar(arv, (int)meio, NULL))
            lo = meio;
        else
            hi = meio;
    }
    return lo;
}

bool quadros_abrir(Quadros *q, const char *dados, const char *raiz, int nslots)
{
    *q = (Quadros){0};
    if (!bmais_abrir_leitura(&q->arv, dados, raiz))
        return false;

    /* O número de quadros não está gravado em lugar nenhum, por isso ele é
     * deduzido do total de chaves. A divisão inteira descarta um eventual
     * quadro incompleto no final. */
    q->total_chaves = ultima_chave(&q->arv) + 1;
    q->nquadros = (int)(q->total_chaves / VIDEO_CHAVES_QUADRO);
    if (q->nquadros <= 0)
        goto erro;

    if (!hash_criar(&q->indice, (size_t)q->nquadros)
        || !hash_criar(&q->mapa_cache, (size_t)nslots * 2))
        goto erro;

    q->nslots = nslots;
    q->slots = calloc((size_t)nslots, sizeof *q->slots);
    if (!q->slots)
        goto erro;

    /* Cada slot recebe espaço para um quadro e, além disso, já entra na lista
     * LRU. No começo a ordem não importa, já que todos estão livres. */
    for (int i = 0; i < nslots; i++) {
        q->slots[i].quadro = -1;
        q->slots[i].dados = malloc(VIDEO_BYTES_QUADRO);
        if (!q->slots[i].dados)
            goto erro;
        q->slots[i].ant = i > 0 ? &q->slots[i - 1] : NULL;
        q->slots[i].prox = i + 1 < nslots ? &q->slots[i + 1] : NULL;
    }
    q->cabeca = &q->slots[0];
    q->cauda = &q->slots[nslots - 1];
    return true;

erro:
    /* quadros_fechar sabe lidar com estruturas criadas pela metade, porque
     * tudo começou zerado. */
    quadros_fechar(q);
    return false;
}

void quadros_fechar(Quadros *q)
{
    if (q->slots) {
        for (int i = 0; i < q->nslots; i++)
            free(q->slots[i].dados);
        free(q->slots);
    }
    if (q->indice.baldes) {
        /* Os valores do índice são Local* alocados por este módulo, então
         * cabe a ele liberá-los antes de destruir a tabela. */
        for (size_t i = 0; i < q->indice.capacidade; i++)
            for (HashNo *no = q->indice.baldes[i]; no; no = no->prox)
                free(no->valor);
        hash_destruir(&q->indice);
    }
    /* No mapa do cache, por outro lado, os valores apontam para os slots,
     * que já foram liberados acima. */
    if (q->mapa_cache.baldes)
        hash_destruir(&q->mapa_cache);
    bmais_fechar(&q->arv);
    q->slots = NULL;
}

/* Move um slot para a cabeça da lista, marcando-o como o mais recente.
 * Como a lista é duplamente encadeada, retirar e reinserir custa O(1). */
static void lru_para_frente(Quadros *q, Slot *s)
{
    if (q->cabeca == s)
        return;

    /* Retira o slot do lugar atual, ligando o vizinho anterior ao seguinte. */
    if (s->ant)
        s->ant->prox = s->prox;
    if (s->prox)
        s->prox->ant = s->ant;
    if (q->cauda == s)
        q->cauda = s->ant;

    /* Em seguida, coloca o slot antes da cabeça atual. */
    s->ant = NULL;
    s->prox = q->cabeca;
    q->cabeca->ant = s;
    q->cabeca = s;
}

/* Diz em qual folha e posição o quadro f começa.
 *
 * Se o quadro já foi localizado antes, a resposta vem do índice em O(1).
 * Caso contrário, a árvore é descida uma única vez e o resultado é guardado,
 * de forma que da segunda vez em diante a descida não acontece mais. */
static Local *localizar_quadro(Quadros *q, int f)
{
    Local *l = hash_buscar(&q->indice, f);
    if (l)
        return l;

    l = malloc(sizeof *l);
    if (!l)
        return NULL;
    q->buscas_arvore++;
    if (!bmais_localizar(&q->arv, f * VIDEO_CHAVES_QUADRO, &l->folha, &l->pos)
        || !hash_inserir(&q->indice, f, l)) {
        free(l);
        return NULL;
    }
    return l;
}

const uint8_t *quadros_obter(Quadros *q, int f)
{
    if (f < 0 || f >= q->nquadros)
        return NULL;

    /* 1. O quadro está no cache? Se sim, basta marcá-lo como recente. */
    Slot *s = hash_buscar(&q->mapa_cache, f);
    if (s) {
        q->acertos++;
        lru_para_frente(q, s);
        return s->dados;
    }
    q->faltas++;

    /* 2. Não está, portanto é preciso saber onde ele começa na árvore. */
    Local *l = localizar_quadro(q, f);
    if (!l)
        return NULL;

    /* O quadro vai ocupar o slot da cauda, que é o usado há mais tempo.
     * Por isso o quadro que estava ali sai do mapa do cache. */
    s = q->cauda;
    if (s->quadro >= 0)
        hash_remover(&q->mapa_cache, s->quadro);
    s->quadro = -1;

    /* 3. Lê as 12.150 chaves do quadro seguindo o encadeamento das folhas e,
     * ao mesmo tempo, confere se as chaves são as esperadas. */
    long n = bmais_ler_sequencia(&q->arv, l->folha, l->pos, VIDEO_CHAVES_QUADRO,
                                 f * VIDEO_CHAVES_QUADRO, s->dados);
    if (n != VIDEO_BYTES_QUADRO)
        return NULL;

    /* Por fim registra o quadro no cache como o mais recente. */
    s->quadro = f;
    hash_inserir(&q->mapa_cache, f, s);
    lru_para_frente(q, s);
    return s->dados;
}
