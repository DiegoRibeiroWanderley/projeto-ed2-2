#ifndef FILTROS_H
#define FILTROS_H

#include <stdbool.h>
#include <stdint.h>

/* Filtros de imagem aplicados diretamente sobre os planos Y, U e V.
 *
 * Trabalhar em YUV é conveniente porque brilho e cor ficam separados. Assim,
 * por exemplo, tirar a cor é só neutralizar U e V, enquanto mexer no brilho
 * é só alterar Y. A ordem do enum coincide com as teclas 0 a 5 do player. */
typedef enum {
    FILTRO_NENHUM,
    FILTRO_CINZA,
    FILTRO_NEGATIVO,
    FILTRO_SEPIA,
    FILTRO_BRILHO,
    FILTRO_CONTRASTE,
    FILTRO_TOTAL   /* não é um filtro, apenas conta quantos existem */
} Filtro;

const char *filtro_nome(Filtro f);

/* Escreve em dest o quadro orig com o filtro aplicado. O original não é
 * alterado, já que ele pode estar no cache e ser reaproveitado. */
void filtro_aplicar(Filtro f, const uint8_t *orig, uint8_t *dest);

/* Converte o quadro para RGB e o grava como imagem PPM (formato P6). */
bool exportar_ppm(const uint8_t *quadro, const char *caminho);

#endif
