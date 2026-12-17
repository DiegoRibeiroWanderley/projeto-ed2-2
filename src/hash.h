#ifndef HASH_H
#define HASH_H

#include <stdbool.h>
#include <stddef.h>

/* Tabela de dispersão que associa uma chave inteira a um valor qualquer.
 *
 * As colisões são tratadas por encadeamento separado, isto é, cada balde é uma
 * lista ligada com todas as chaves que caíram nele. A posição do balde vem do
 * método multiplicativo de Knuth e, além disso, a tabela dobra de tamanho
 * sempre que o fator de carga passa de 0,75, de modo que as listas continuam
 * curtas e as operações ficam O(1) em média.
 *
 * O projeto usa a tabela em dois lugares: no índice quadro -> folha e no mapa
 * do cache LRU, ambos em quadros.c. */

/* Um elemento da lista ligada de um balde. */
typedef struct HashNo {
    int chave;
    void *valor;          /* o dono da tabela decide o que o ponteiro guarda */
    struct HashNo *prox;  /* próximo elemento do mesmo balde */
} HashNo;

typedef struct {
    HashNo **baldes;      /* vetor de listas ligadas */
    size_t capacidade;    /* número de baldes, sempre potência de 2 */
    size_t tamanho;       /* número de chaves guardadas */
    unsigned bits;        /* log2(capacidade), usado pela função de dispersão */
    long colisoes;        /* quantas inserções caíram num balde já ocupado */
} Hash;

bool hash_criar(Hash *h, size_t capacidade_inicial);
void hash_destruir(Hash *h);

/* Se a chave já existir, apenas o valor é substituído. */
bool hash_inserir(Hash *h, int chave, void *valor);

/* Devolve NULL quando a chave não está na tabela. */
void *hash_buscar(const Hash *h, int chave);

bool hash_remover(Hash *h, int chave);

#endif
