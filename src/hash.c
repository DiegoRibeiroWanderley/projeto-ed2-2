#include "hash.h"

#include <stdint.h>
#include <stdlib.h>

/* Função de dispersão pelo método multiplicativo.
 *
 * A chave é multiplicada por 2^32 / phi (a razão áurea), e então os bits mais
 * altos do resultado viram o índice do balde. Como a constante é irracional
 * na prática, chaves vizinhas como 0, 1, 2 caem em baldes bem espalhados,
 * o que é importante aqui porque os números dos quadros são sequenciais. */
static size_t dispersar(int chave, unsigned bits)
{
    return (size_t)(((uint32_t)chave * 2654435769u) >> (32 - bits));
}

bool hash_criar(Hash *h, size_t capacidade_inicial)
{
    /* A capacidade precisa ser potência de 2 porque a função de dispersão
     * aproveita exatamente "bits" bits do produto. Portanto arredondamos
     * para cima, começando em 16 baldes. */
    h->bits = 4;
    while (((size_t)1 << h->bits) < capacidade_inicial && h->bits < 30)
        h->bits++;
    h->capacidade = (size_t)1 << h->bits;
    h->tamanho = 0;
    h->colisoes = 0;

    /* calloc deixa todos os baldes como NULL, ou seja, listas vazias. */
    h->baldes = calloc(h->capacidade, sizeof *h->baldes);
    return h->baldes != NULL;
}

void hash_destruir(Hash *h)
{
    /* Percorre cada lista liberando os elementos. Os valores, entretanto,
     * pertencem a quem usa a tabela e por isso não são liberados aqui. */
    for (size_t i = 0; i < h->capacidade; i++) {
        HashNo *no = h->baldes[i];
        while (no) {
            HashNo *prox = no->prox;
            free(no);
            no = prox;
        }
    }
    free(h->baldes);
    h->baldes = NULL;
    h->capacidade = h->tamanho = 0;
}

/* Dobra o número de baldes e redistribui as chaves.
 *
 * Como o índice depende da capacidade, cada elemento precisa ser recalculado.
 * Os nós das listas são apenas religados, sem copiar nem alocar de novo. */
static bool redimensionar(Hash *h)
{
    unsigned bits = h->bits + 1;
    size_t cap = (size_t)1 << bits;
    HashNo **novos = calloc(cap, sizeof *novos);
    if (!novos)
        return false;

    for (size_t i = 0; i < h->capacidade; i++) {
        HashNo *no = h->baldes[i];
        while (no) {
            HashNo *prox = no->prox;
            size_t j = dispersar(no->chave, bits);
            no->prox = novos[j];   /* insere no início da nova lista */
            novos[j] = no;
            no = prox;
        }
    }
    free(h->baldes);
    h->baldes = novos;
    h->capacidade = cap;
    h->bits = bits;
    return true;
}

bool hash_inserir(Hash *h, int chave, void *valor)
{
    size_t i = dispersar(chave, h->bits);

    /* Primeiro verifica se a chave já existe, pois nesse caso basta trocar
     * o valor sem criar outro elemento. */
    for (HashNo *no = h->baldes[i]; no; no = no->prox) {
        if (no->chave == chave) {
            no->valor = valor;
            return true;
        }
    }

    /* A chave é nova. Se a tabela passaria de 75% de ocupação, ela cresce
     * antes, e então o índice precisa ser recalculado. */
    if ((h->tamanho + 1) * 4 > h->capacidade * 3) {
        if (!redimensionar(h))
            return false;
        i = dispersar(chave, h->bits);
    }

    HashNo *no = malloc(sizeof *no);
    if (!no)
        return false;
    if (h->baldes[i])
        h->colisoes++;   /* o balde já tinha alguém, logo houve colisão */

    /* Insere no início da lista, porque assim a operação é O(1). */
    no->chave = chave;
    no->valor = valor;
    no->prox = h->baldes[i];
    h->baldes[i] = no;
    h->tamanho++;
    return true;
}

void *hash_buscar(const Hash *h, int chave)
{
    /* Calcula o balde e, em seguida, percorre apenas a lista dele. */
    for (HashNo *no = h->baldes[dispersar(chave, h->bits)]; no; no = no->prox)
        if (no->chave == chave)
            return no->valor;
    return NULL;
}

bool hash_remover(Hash *h, int chave)
{
    /* p aponta para o ponteiro que leva ao elemento atual. Dessa forma a
     * remoção funciona igual tanto no início quanto no meio da lista. */
    HashNo **p = &h->baldes[dispersar(chave, h->bits)];
    while (*p) {
        if ((*p)->chave == chave) {
            HashNo *no = *p;
            *p = no->prox;   /* o anterior passa a apontar para o seguinte */
            free(no);
            h->tamanho--;
            return true;
        }
        p = &(*p)->prox;
    }
    return false;
}
