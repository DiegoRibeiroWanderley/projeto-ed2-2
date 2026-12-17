#ifndef QUADROS_H
#define QUADROS_H

#include "bmais.h"
#include "hash.h"

#include <stdint.h>

/* Fonte de quadros lida diretamente da árvore B+.
 *
 * O player pede "o quadro f" e este módulo devolve os 12.441.600 bytes dele.
 * Para isso, quadros_obter(f) tenta três caminhos, do mais barato ao mais caro:
 *
 *   1. Cache LRU: se o quadro foi lido recentemente, ele ainda está na
 *      memória e é devolvido na hora.
 *   2. Índice: uma tabela de dispersão diz em qual folha e posição o quadro
 *      começa, portanto não é preciso descer a árvore. Na primeira vez que
 *      um quadro é pedido, entretanto, a informação ainda não existe e então
 *      é feita a busca raiz -> folha, cujo resultado fica guardado.
 *   3. Leitura: a partir dessa folha, as 12.150 chaves do quadro são lidas
 *      seguindo o encadeamento das folhas.
 */

/* Uma posição do cache, capaz de guardar um quadro inteiro.
 * Os slots formam uma lista duplamente encadeada em ordem de uso, de modo que
 * a cabeça é o mais recente e a cauda é o próximo a ser descartado. */
typedef struct Slot {
    int quadro;              /* qual quadro está aqui, ou -1 se estiver livre */
    uint8_t *dados;          /* 12.441.600 bytes */
    struct Slot *ant, *prox;
} Slot;

/* Onde um quadro começa dentro da árvore. */
typedef struct {
    int folha;  /* número do nó folha no arquivo */
    int pos;    /* índice do item dentro dessa folha */
} Local;

typedef struct {
    BMais arv;
    int nquadros;
    long total_chaves;

    Hash indice;      /* quadro -> Local* */
    Hash mapa_cache;  /* quadro -> Slot*, para achar um quadro no cache em O(1) */
    Slot *slots;
    int nslots;
    Slot *cabeca, *cauda;

    /* Estatísticas mostradas no título da janela do player. */
    long acertos, faltas;   /* consultas ao cache */
    long buscas_arvore;     /* quantas vezes a árvore foi descida da raiz */
} Quadros;

/* Abre a árvore, descobre quantos quadros existem e aloca o cache com
 * nslots quadros. */
bool quadros_abrir(Quadros *q, const char *dados, const char *raiz, int nslots);
void quadros_fechar(Quadros *q);

/* Devolve um ponteiro para os bytes do quadro f, ou NULL em caso de erro.
 * Como o ponteiro aponta para dentro do cache, ele só é válido até que esse
 * slot seja reaproveitado por outro quadro. */
const uint8_t *quadros_obter(Quadros *q, int f);

#endif
