#ifndef QUADROS_H
#define QUADROS_H

#include "bmais.h"
#include "hash.h"

#include <stdint.h>

/* Fonte de quadros lida diretamente da árvore B+.
 *
 * quadros_obter(f):
 *   1. cache LRU (tabela de dispersão quadro -> slot + lista duplamente encadeada)
 *   2. índice (tabela de dispersão quadro -> folha/posição da chave f*12150);
 *      na 1ª vez faz a busca na árvore (bmais_localizar) e guarda o resultado
 *   3. lê as 12.150 chaves do quadro seguindo o encadeamento das folhas
 */

typedef struct Slot {
    int quadro;              /* -1 se livre */
    uint8_t *dados;
    struct Slot *ant, *prox; /* lista LRU: cabeça = mais recente */
} Slot;

typedef struct {
    int folha, pos;
} Local;

typedef struct {
    BMais arv;
    int nquadros;
    long total_chaves;

    Hash indice;      /* quadro -> Local* */
    Hash mapa_cache;  /* quadro -> Slot*  */
    Slot *slots;
    int nslots;
    Slot *cabeca, *cauda;

    long acertos, faltas;   /* cache */
    long buscas_arvore;     /* descidas raiz -> folha */
} Quadros;

bool quadros_abrir(Quadros *q, const char *dados, const char *raiz, int nslots);
void quadros_fechar(Quadros *q);

/* Ponteiro para os 12.441.600 bytes do quadro f (válido até a próxima
 * chamada que cause despejo do cache). NULL em erro. */
const uint8_t *quadros_obter(Quadros *q, int f);

#endif
