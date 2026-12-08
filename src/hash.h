#ifndef HASH_H
#define HASH_H

#include <stdbool.h>
#include <stddef.h>

/* Tabela de dispersão com encadeamento separado: chave int -> valor (void*).
 * Função de dispersão multiplicativa (Knuth); dobra de tamanho quando o
 * fator de carga passa de 0,75. */

typedef struct HashNo {
    int chave;
    void *valor;
    struct HashNo *prox;
} HashNo;

typedef struct {
    HashNo **baldes;
    size_t capacidade; /* sempre potência de 2 */
    size_t tamanho;
    unsigned bits;
    long colisoes;     /* inserções que caíram em balde não vazio */
} Hash;

bool hash_criar(Hash *h, size_t capacidade_inicial);
void hash_destruir(Hash *h);
bool hash_inserir(Hash *h, int chave, void *valor); /* substitui se existir */
void *hash_buscar(const Hash *h, int chave);       /* NULL se não existir */
bool hash_remover(Hash *h, int chave);

#endif
