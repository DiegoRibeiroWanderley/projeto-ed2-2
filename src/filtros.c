#include "filtros.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *NOMES[FILTRO_TOTAL] = {
    "nenhum", "cinza", "negativo", "sepia", "brilho", "contraste",
};

const char *filtro_nome(Filtro f)
{
    return (f >= 0 && f < FILTRO_TOTAL) ? NOMES[f] : "?";
}

/* Limita um valor ao intervalo de um byte, pois somar ou multiplicar pode
 * passar de 255 ou ficar abaixo de 0. */
static uint8_t saturar(int v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* Aplica ao plano Y uma tabela de consulta (LUT) de 256 posições.
 * Como um byte só tem 256 valores possíveis, a conta do filtro é feita uma vez
 * por valor e depois cada pixel apenas consulta a tabela, o que é bem mais
 * rápido do que refazer a conta 8 milhões de vezes. */
static void mapear_y(const uint8_t *orig, uint8_t *dest, const uint8_t lut[256])
{
    for (int i = 0; i < VIDEO_BYTES_Y; i++)
        dest[i] = lut[orig[i]];
}

void filtro_aplicar(Filtro f, const uint8_t *orig, uint8_t *dest)
{
    /* Ponteiros para o começo do plano Y e do trecho UV (U seguido de V). */
    const uint8_t *oy = orig, *ouv = orig + VIDEO_BYTES_Y;
    uint8_t *dy = dest, *duv = dest + VIDEO_BYTES_Y;
    const int nuv = 2 * VIDEO_BYTES_UV;
    uint8_t lut[256];

    switch (f) {
    case FILTRO_CINZA:
        /* O brilho é mantido, mas U e V recebem 128, que é o valor neutro
         * (sem cor), e por isso a imagem fica em tons de cinza. */
        memcpy(dy, oy, VIDEO_BYTES_Y);
        memset(duv, 128, (size_t)nuv);
        break;

    case FILTRO_NEGATIVO:
        /* Inverter os três planos inverte tanto o brilho quanto a cor. */
        for (int i = 0; i < VIDEO_BYTES_QUADRO; i++)
            dest[i] = (uint8_t)(255 - orig[i]);
        break;

    case FILTRO_SEPIA:
        /* Mantém o brilho, porém troca a cor de todos os pixels por um mesmo
         * tom amarronzado: U um pouco abaixo de 128 puxa para o amarelo e V
         * um pouco acima puxa para o vermelho. */
        memcpy(dy, oy, VIDEO_BYTES_Y);
        memset(duv, 114, VIDEO_BYTES_UV);
        memset(duv + VIDEO_BYTES_UV, 144, VIDEO_BYTES_UV);
        break;

    case FILTRO_BRILHO:
        /* Soma 40 ao brilho de todos os pixels, enquanto a cor fica igual. */
        for (int i = 0; i < 256; i++)
            lut[i] = saturar(i + 40);
        mapear_y(oy, dy, lut);
        memcpy(duv, ouv, (size_t)nuv);
        break;

    case FILTRO_CONTRASTE:
        /* Afasta os valores do meio (128) multiplicando a distância por 1,5,
         * de modo que o escuro fica mais escuro e o claro mais claro. A mesma
         * conta em U e V, além disso, deixa as cores mais saturadas. */
        for (int i = 0; i < 256; i++)
            lut[i] = saturar((i - 128) * 3 / 2 + 128);
        mapear_y(oy, dy, lut);
        for (int i = 0; i < nuv; i++)
            duv[i] = saturar((ouv[i] - 128) * 3 / 2 + 128);
        break;

    default:
        /* Sem filtro, a cópia é direta. */
        memcpy(dest, orig, VIDEO_BYTES_QUADRO);
    }
}

bool exportar_ppm(const uint8_t *quadro, const char *caminho)
{
    FILE *fp = fopen(caminho, "wb");
    if (!fp)
        return false;

    /* O PPM é um dos formatos de imagem mais simples: um cabeçalho de texto
     * com largura, altura e valor máximo, seguido dos pixels em RGB. */
    fprintf(fp, "P6\n%d %d\n255\n", VIDEO_LARGURA, VIDEO_ALTURA);

    const uint8_t *py = quadro;
    const uint8_t *pu = quadro + VIDEO_BYTES_Y;
    const uint8_t *pv = pu + VIDEO_BYTES_UV;

    /* A imagem é gravada linha por linha, então basta um buffer de uma linha. */
    uint8_t *linha = malloc((size_t)VIDEO_LARGURA * 3);
    if (!linha) {
        fclose(fp);
        return false;
    }

    for (int y = 0; y < VIDEO_ALTURA; y++) {
        for (int x = 0; x < VIDEO_LARGURA; x++) {
            int Y = py[y * VIDEO_LARGURA + x];

            /* Como U e V têm metade da resolução nos dois eixos, quatro pixels
             * vizinhos compartilham a mesma posição nesses planos. */
            int iuv = (y / 2) * (VIDEO_LARGURA / 2) + x / 2;
            int U = pu[iuv] - 128, V = pv[iuv] - 128;

            /* Conversão BT.601 de YUV para RGB. Os coeficientes (1,402,
             * 0,344, 0,714 e 1,772) foram multiplicados por 256, portanto as
             * contas usam apenas inteiros e o deslocamento >> 8 divide por 256
             * no final. */
            linha[3 * x + 0] = saturar(Y + ((359 * V) >> 8));
            linha[3 * x + 1] = saturar(Y - ((88 * U + 183 * V) >> 8));
            linha[3 * x + 2] = saturar(Y + ((454 * U) >> 8));
        }
        fwrite(linha, 3, VIDEO_LARGURA, fp);
    }
    free(linha);
    return fclose(fp) == 0;
}
