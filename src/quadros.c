#include "quadros.h"
#include "video.h"

#include <stdlib.h>

/* Maior chave presente. Como as chaves são 0,1,2,... sem buracos, "existe(k)"
 * é monótona: busca exponencial para achar um limite e depois binária.
 * Cerca de 2*log2(n) chamadas a bmais_buscar. */
static long ultima_chave(BMais *arv)
{
    if (!bmais_buscar(arv, 0, NULL))
        return -1;
    long lo = 0, hi = 1;
    while (hi < 0x7fffffffL && bmais_buscar(arv, (int)hi, NULL)) {
        lo = hi;
        hi *= 2;
    }
    if (hi > 0x7fffffffL)
        hi = 0x7fffffffL;
    /* invariante: existe(lo), !existe(hi) */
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
    for (int i = 0; i < nslots; i++) {
        q->slots[i].quadro = -1;
        q->slots[i].dados = malloc(VIDEO_BYTES_QUADRO);
        if (!q->slots[i].dados)
            goto erro;
        /* lista inicial: slots livres em ordem */
        q->slots[i].ant = i > 0 ? &q->slots[i - 1] : NULL;
        q->slots[i].prox = i + 1 < nslots ? &q->slots[i + 1] : NULL;
    }
    q->cabeca = &q->slots[0];
    q->cauda = &q->slots[nslots - 1];
    return true;

erro:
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
        /* os valores do índice são Local* alocados aqui */
        for (size_t i = 0; i < q->indice.capacidade; i++)
            for (HashNo *no = q->indice.baldes[i]; no; no = no->prox)
                free(no->valor);
        hash_destruir(&q->indice);
    }
    if (q->mapa_cache.baldes)
        hash_destruir(&q->mapa_cache);
    bmais_fechar(&q->arv);
    q->slots = NULL;
}

static void lru_para_frente(Quadros *q, Slot *s)
{
    if (q->cabeca == s)
        return;
    /* retira */
    if (s->ant)
        s->ant->prox = s->prox;
    if (s->prox)
        s->prox->ant = s->ant;
    if (q->cauda == s)
        q->cauda = s->ant;
    /* insere na cabeça */
    s->ant = NULL;
    s->prox = q->cabeca;
    q->cabeca->ant = s;
    q->cabeca = s;
}

/* Onde começa o quadro f na árvore: índice hash ou, se ainda não visto,
 * busca raiz -> folha. */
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

    Slot *s = hash_buscar(&q->mapa_cache, f);
    if (s) {
        q->acertos++;
        lru_para_frente(q, s);
        return s->dados;
    }
    q->faltas++;

    Local *l = localizar_quadro(q, f);
    if (!l)
        return NULL;

    /* despeja o menos recentemente usado (cauda) */
    s = q->cauda;
    if (s->quadro >= 0)
        hash_remover(&q->mapa_cache, s->quadro);
    s->quadro = -1;

    long n = bmais_ler_sequencia(&q->arv, l->folha, l->pos, VIDEO_CHAVES_QUADRO,
                                 f * VIDEO_CHAVES_QUADRO, s->dados);
    if (n != VIDEO_BYTES_QUADRO)
        return NULL;

    s->quadro = f;
    hash_inserir(&q->mapa_cache, f, s);
    lru_para_frente(q, s);
    return s->dados;
}
