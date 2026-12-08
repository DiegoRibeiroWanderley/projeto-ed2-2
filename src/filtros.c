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

static uint8_t saturar(int v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* Tabela de 256 entradas aplicada ao plano Y. */
static void mapear_y(const uint8_t *orig, uint8_t *dest, const uint8_t lut[256])
{
    for (int i = 0; i < VIDEO_BYTES_Y; i++)
        dest[i] = lut[orig[i]];
}

void filtro_aplicar(Filtro f, const uint8_t *orig, uint8_t *dest)
{
    const uint8_t *oy = orig, *ouv = orig + VIDEO_BYTES_Y;
    uint8_t *dy = dest, *duv = dest + VIDEO_BYTES_Y;
    const int nuv = 2 * VIDEO_BYTES_UV;
    uint8_t lut[256];

    switch (f) {
    case FILTRO_CINZA: /* só luminância: crominância neutra */
        memcpy(dy, oy, VIDEO_BYTES_Y);
        memset(duv, 128, (size_t)nuv);
        break;
    case FILTRO_NEGATIVO: /* inverte brilho e cor */
        for (int i = 0; i < VIDEO_BYTES_QUADRO; i++)
            dest[i] = (uint8_t)(255 - orig[i]);
        break;
    case FILTRO_SEPIA: /* luminância original + cor fixa amarronzada */
        memcpy(dy, oy, VIDEO_BYTES_Y);
        memset(duv, 114, VIDEO_BYTES_UV);                  /* U */
        memset(duv + VIDEO_BYTES_UV, 144, VIDEO_BYTES_UV); /* V */
        break;
    case FILTRO_BRILHO:
        for (int i = 0; i < 256; i++)
            lut[i] = saturar(i + 40);
        mapear_y(oy, dy, lut);
        memcpy(duv, ouv, (size_t)nuv);
        break;
    case FILTRO_CONTRASTE:
        for (int i = 0; i < 256; i++)
            lut[i] = saturar((i - 128) * 3 / 2 + 128);
        mapear_y(oy, dy, lut);
        for (int i = 0; i < nuv; i++) /* realça a saturação também */
            duv[i] = saturar((ouv[i] - 128) * 3 / 2 + 128);
        break;
    default:
        memcpy(dest, orig, VIDEO_BYTES_QUADRO);
    }
}

bool exportar_ppm(const uint8_t *quadro, const char *caminho)
{
    FILE *fp = fopen(caminho, "wb");
    if (!fp)
        return false;
    fprintf(fp, "P6\n%d %d\n255\n", VIDEO_LARGURA, VIDEO_ALTURA);

    const uint8_t *py = quadro;
    const uint8_t *pu = quadro + VIDEO_BYTES_Y;
    const uint8_t *pv = pu + VIDEO_BYTES_UV;
    uint8_t *linha = malloc((size_t)VIDEO_LARGURA * 3);
    if (!linha) {
        fclose(fp);
        return false;
    }

    for (int y = 0; y < VIDEO_ALTURA; y++) {
        for (int x = 0; x < VIDEO_LARGURA; x++) {
            int Y = py[y * VIDEO_LARGURA + x];
            int iuv = (y / 2) * (VIDEO_LARGURA / 2) + x / 2;
            int U = pu[iuv] - 128, V = pv[iuv] - 128;
            /* BT.601 (faixa completa), em ponto fixo */
            linha[3 * x + 0] = saturar(Y + ((359 * V) >> 8));
            linha[3 * x + 1] = saturar(Y - ((88 * U + 183 * V) >> 8));
            linha[3 * x + 2] = saturar(Y + ((454 * U) >> 8));
        }
        fwrite(linha, 3, VIDEO_LARGURA, fp);
    }
    free(linha);
    return fclose(fp) == 0;
}
