#include "hash.h"

#include <stdint.h>
#include <stdlib.h>

static size_t dispersar(int chave, unsigned bits)
{
    /* método multiplicativo: (k * A) >> (32 - bits), A = 2^32 / phi */
    return (size_t)(((uint32_t)chave * 2654435769u) >> (32 - bits));
}

bool hash_criar(Hash *h, size_t capacidade_inicial)
{
    h->bits = 4;
    while (((size_t)1 << h->bits) < capacidade_inicial && h->bits < 30)
        h->bits++;
    h->capacidade = (size_t)1 << h->bits;
    h->tamanho = 0;
    h->colisoes = 0;
    h->baldes = calloc(h->capacidade, sizeof *h->baldes);
    return h->baldes != NULL;
}

void hash_destruir(Hash *h)
{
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
            no->prox = novos[j];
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
    for (HashNo *no = h->baldes[i]; no; no = no->prox) {
        if (no->chave == chave) {
            no->valor = valor;
            return true;
        }
    }
    if ((h->tamanho + 1) * 4 > h->capacidade * 3) {
        if (!redimensionar(h))
            return false;
        i = dispersar(chave, h->bits);
    }
    HashNo *no = malloc(sizeof *no);
    if (!no)
        return false;
    if (h->baldes[i])
        h->colisoes++;
    no->chave = chave;
    no->valor = valor;
    no->prox = h->baldes[i];
    h->baldes[i] = no;
    h->tamanho++;
    return true;
}

void *hash_buscar(const Hash *h, int chave)
{
    for (HashNo *no = h->baldes[dispersar(chave, h->bits)]; no; no = no->prox)
        if (no->chave == chave)
            return no->valor;
    return NULL;
}

bool hash_remover(Hash *h, int chave)
{
    HashNo **p = &h->baldes[dispersar(chave, h->bits)];
    while (*p) {
        if ((*p)->chave == chave) {
            HashNo *no = *p;
            *p = no->prox;
            free(no);
            h->tamanho--;
            return true;
        }
        p = &(*p)->prox;
    }
    return false;
}
