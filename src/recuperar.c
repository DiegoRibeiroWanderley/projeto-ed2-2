/* Recupera o vídeo gravado na árvore B+ e o salva como arquivo .yuv.
 *
 * Uso: recuperar [--rapido] <arquivo.dat> <raiz.dat> <saida.yuv>
 *
 * Há dois modos, que produzem exatamente o mesmo arquivo:
 *   - padrão: faz uma bmais_buscar por chave, começando sempre da raiz, ou
 *     seja, 3.645.000 descidas na árvore. É o que o enunciado pede.
 *   - --rapido: desce a árvore só no começo de cada quadro e, a partir dali,
 *     segue o encadeamento das folhas. São apenas 300 descidas, logo cada
 *     folha é lida uma vez em vez de 51.
 */
#include "bmais.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Tempo atual em segundos, usado para medir a duração e a velocidade. */
static double agora(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

/* Mostra o andamento na mesma linha do terminal, já que o \r volta o cursor
 * para o começo da linha sem pular para a próxima. */
static void progresso(long chaves, long long bytes, double inicio)
{
    double dt = agora() - inicio;
    fprintf(stderr, "\r%ld chaves | %.0f MB | %lld quadros | %.1f MB/s   ",
            chaves, bytes / 1e6, bytes / VIDEO_BYTES_QUADRO,
            dt > 0 ? bytes / 1e6 / dt : 0.0);
}

/* Modo padrão: busca as chaves 0, 1, 2... uma a uma.
 *
 * Como as chaves são sequenciais, o laço termina na primeira chave que não
 * existe, e esse é justamente o fim do vídeo. Cada chamada desce da raiz
 * até a folha e devolve apenas 1 KB. */
static long recuperar_buscando(BMais *arv, FILE *out, long long *bytes, double ini)
{
    /* O tItem tem mais de 1 KB, por isso fica no heap em vez da pilha. */
    tItem *item = malloc(sizeof *item);
    long k;
    for (k = 0; bmais_buscar(arv, (int)k, item); k++) {
        if (fwrite(item->dados, 1, (size_t)item->tamanhoDados, out)
                != (size_t)item->tamanhoDados) {
            perror("fwrite");
            break;
        }
        *bytes += item->tamanhoDados;
        if (k % 20000 == 0)   /* atualizar a tela a cada chave seria lento */
            progresso(k, *bytes, ini);
    }
    free(item);
    return k;
}

/* Modo rápido: lê um quadro inteiro por vez.
 *
 * Para cada quadro, bmais_localizar desce a árvore até a primeira chave dele
 * e, em seguida, bmais_ler_sequencia copia as 12.150 chaves seguindo o campo
 * proxima das folhas, sem voltar à raiz. */
static long recuperar_rapido(BMais *arv, FILE *out, long long *bytes, double ini)
{
    unsigned char *buf = malloc(VIDEO_BYTES_QUADRO);
    long k = 0;   /* primeira chave do quadro atual */
    int folha, pos;
    if (!buf)
        return 0;

    while (bmais_localizar(arv, (int)k, &folha, &pos)) {
        long n = bmais_ler_sequencia(arv, folha, pos, VIDEO_CHAVES_QUADRO,
                                     (int)k, buf);

        /* Se o último quadro estiver incompleto, a leitura em bloco falha.
         * Nesse caso as chaves que restam são copiadas uma a uma, e assim
         * nenhum byte do arquivo é perdido. */
        if (n < 0) {
            tItem *item = malloc(sizeof *item);
            while (bmais_buscar(arv, (int)k, item)) {
                fwrite(item->dados, 1, (size_t)item->tamanhoDados, out);
                *bytes += item->tamanhoDados;
                k++;
            }
            free(item);
            break;
        }

        if (fwrite(buf, 1, (size_t)n, out) != (size_t)n) {
            perror("fwrite");
            break;
        }
        *bytes += n;
        k += VIDEO_CHAVES_QUADRO;   /* avança para o início do próximo quadro */
        progresso(k, *bytes, ini);
    }
    free(buf);
    return k;
}

int main(int argc, char **argv)
{
    /* "rapido" vale 1 quando a opção foi passada, e então os demais
     * argumentos ficam deslocados uma posição para a direita. */
    int rapido = argc > 1 && strcmp(argv[1], "--rapido") == 0;
    if (argc - rapido != 4) {
        fprintf(stderr, "Uso: %s [--rapido] <arquivo.dat> <raiz.dat> <saida.yuv>\n",
                argv[0]);
        return 1;
    }
    const char *dados = argv[1 + rapido], *raiz = argv[2 + rapido],
               *saida = argv[3 + rapido];

    /* A árvore é aberta só para leitura, portanto arquivo.dat não corre o
     * risco de ser alterado. */
    BMais arv;
    if (!bmais_abrir_leitura(&arv, dados, raiz)) {
        fprintf(stderr, "Não foi possível abrir %s / %s\n", dados, raiz);
        return 1;
    }
    FILE *out = fopen(saida, "wb");
    if (!out) {
        perror(saida);
        bmais_fechar(&arv);
        return 1;
    }

    printf("Raiz da árvore: nó %d\nModo: %s\n", arv.raiz,
           rapido ? "encadeamento de folhas" : "bmais_buscar por chave");

    long long bytes = 0;
    double ini = agora();
    long chaves = rapido ? recuperar_rapido(&arv, out, &bytes, ini)
                         : recuperar_buscando(&arv, out, &bytes, ini);
    double dt = agora() - ini;
    progresso(chaves, bytes, ini);
    fprintf(stderr, "\n");

    fclose(out);
    bmais_fechar(&arv);

    /* Resumo final. Se o tamanho não for múltiplo de um quadro, algo está
     * errado com os parâmetros do vídeo ou com o arquivo, e por isso avisa. */
    printf("Chaves recuperadas: %ld (0 a %ld)\n", chaves, chaves - 1);
    printf("Bytes escritos:     %lld\n", bytes);
    printf("Quadros 4K:         %lld (%.2f s a %d fps)\n",
           bytes / VIDEO_BYTES_QUADRO,
           (double)(bytes / VIDEO_BYTES_QUADRO) / VIDEO_FPS, VIDEO_FPS);
    printf("Tempo:              %.1f s\n", dt);
    if (bytes % VIDEO_BYTES_QUADRO != 0)
        printf("AVISO: tamanho não é múltiplo de um quadro (%d bytes)\n",
               VIDEO_BYTES_QUADRO);
    return chaves > 0 ? 0 : 1;
}
