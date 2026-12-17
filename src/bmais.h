#ifndef BMAIS_SEM_CABECALHO_H
#define BMAIS_SEM_CABECALHO_H

#include <stdbool.h>
#include <stdio.h>

#define BMAIS_MAX 100

typedef struct {
    int chave;
    unsigned char dados[1024];
    int tamanhoDados;
} tItem;

typedef struct {
    FILE *dados;
    FILE *arquivo_raiz;
    char nome_dados[260];
    int raiz;
} BMais;

bool bmais_abrir(BMais *arvore, const char *dados, const char *raiz);
void bmais_fechar(BMais *arvore);
bool bmais_limpar(BMais *arvore);

bool bmais_inserir(BMais *arvore, tItem item);
bool bmais_remover(BMais *arvore, int chave);
bool bmais_buscar(BMais *arvore, int chave, tItem *item);

/* ===== EXTENSÃO (trabalho de recuperação de vídeo) ===== */

/* Abre a árvore somente para leitura, de modo que arquivo.dat nunca é
 * alterado. */
bool bmais_abrir_leitura(BMais *arvore, const char *dados, const char *raiz);

/* Desce da raiz como bmais_buscar, mas devolve onde o item está (número da
 * folha e posição dentro dela) em vez de copiá-lo. */
bool bmais_localizar(BMais *arvore, int chave, int *folha, int *pos);

/* Copia os dados de qtd itens seguidos a partir de (folha, pos), seguindo o
 * encadeamento proxima entre as folhas. Devolve o total de bytes copiados ou
 * -1 em caso de erro. Se chave_inicial for maior ou igual a 0, também confere
 * se as chaves lidas são consecutivas a partir dela. */
long bmais_ler_sequencia(BMais *arvore, int folha, int pos, int qtd,
                         int chave_inicial, unsigned char *dest);

#endif
