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

/* Abre a árvore somente para leitura ("rb"): não altera arquivo.dat. */
bool bmais_abrir_leitura(BMais *arvore, const char *dados, const char *raiz);

/* Desce da raiz como bmais_buscar, mas devolve o número da folha e a posição
 * do item com a chave dentro dela. */
bool bmais_localizar(BMais *arvore, int chave, int *folha, int *pos);

/* Copia os dados de `qtd` itens consecutivos a partir de (folha, pos), seguindo
 * o encadeamento `proxima` entre folhas. Devolve o total de bytes copiados
 * (ou -1 em erro). Se `chave_inicial` >= 0, confere se as chaves são
 * consecutivas a partir dela. */
long bmais_ler_sequencia(BMais *arvore, int folha, int pos, int qtd,
                         int chave_inicial, unsigned char *dest);

#endif
