#ifndef FILTROS_H
#define FILTROS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FILTRO_NENHUM,
    FILTRO_CINZA,
    FILTRO_NEGATIVO,
    FILTRO_SEPIA,
    FILTRO_BRILHO,
    FILTRO_CONTRASTE,
    FILTRO_TOTAL
} Filtro;

const char *filtro_nome(Filtro f);

/* Aplica o filtro de `orig` para `dest` (quadro yuv420p 3840x2160). */
void filtro_aplicar(Filtro f, const uint8_t *orig, uint8_t *dest);

/* Converte o quadro yuv420p para RGB (BT.601) e salva como PPM (P6). */
bool exportar_ppm(const uint8_t *quadro, const char *caminho);

#endif
