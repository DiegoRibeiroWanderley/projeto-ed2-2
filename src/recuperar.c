/* Nível 1: recupera o vídeo gravado na árvore B+ buscando as chaves 0, 1, 2...
 *
 * Uso: recuperar [--rapido] <arquivo.dat> <raiz.dat> <saida.yuv>
 *   padrão   : uma bmais_buscar() por chave (busca oficial da árvore)
 *   --rapido : localiza a chave 0 e percorre as folhas pelo encadeamento
 */
#include "bmais.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double agora(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void progresso(long chaves, long long bytes, double inicio)
{
    double dt = agora() - inicio;
    fprintf(stderr, "\r%ld chaves | %.0f MB | %lld quadros | %.1f MB/s   ",
            chaves, bytes / 1e6, bytes / VIDEO_BYTES_QUADRO,
            dt > 0 ? bytes / 1e6 / dt : 0.0);
}

/* Uma busca na árvore por chave, como pede o enunciado. */
static long recuperar_buscando(BMais *arv, FILE *out, long long *bytes, double ini)
{
    tItem *item = malloc(sizeof *item);
    long k;
    for (k = 0; bmais_buscar(arv, (int)k, item); k++) {
        if (fwrite(item->dados, 1, (size_t)item->tamanhoDados, out)
                != (size_t)item->tamanhoDados) {
            perror("fwrite");
            break;
        }
        *bytes += item->tamanhoDados;
        if (k % 20000 == 0)
            progresso(k, *bytes, ini);
    }
    free(item);
    return k;
}

/* Busca só a chave 0 e segue o encadeamento das folhas, um quadro por vez. */
static long recuperar_rapido(BMais *arv, FILE *out, long long *bytes, double ini)
{
    unsigned char *buf = malloc(VIDEO_BYTES_QUADRO);
    long k = 0;
    int folha, pos;
    if (!buf)
        return 0;

    /* Cada quadro começa em f*12150: localizar() + ler_sequencia(). */
    while (bmais_localizar(arv, (int)k, &folha, &pos)) {
        /* se o último quadro estiver incompleto, cai para busca chave a chave */
        long n = bmais_ler_sequencia(arv, folha, pos, VIDEO_CHAVES_QUADRO,
                                     (int)k, buf);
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
        k += VIDEO_CHAVES_QUADRO;
        progresso(k, *bytes, ini);
    }
    free(buf);
    return k;
}

int main(int argc, char **argv)
{
    int rapido = argc > 1 && strcmp(argv[1], "--rapido") == 0;
    if (argc - rapido != 4) {
        fprintf(stderr, "Uso: %s [--rapido] <arquivo.dat> <raiz.dat> <saida.yuv>\n",
                argv[0]);
        return 1;
    }
    const char *dados = argv[1 + rapido], *raiz = argv[2 + rapido],
               *saida = argv[3 + rapido];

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
