#ifndef VIDEO_H
#define VIDEO_H

/* Parâmetros fixos do vídeo guardado na árvore.
 *
 * Um arquivo .yuv não tem cabeçalho, portanto a resolução e o formato precisam
 * vir de fora. Neste caso eles vêm do enunciado: yuv420p, 3840x2160, 30 fps.
 * Todas as contas do projeto partem destes valores, por isso ficam reunidos
 * aqui em vez de espalhados pelo código. */

#define VIDEO_LARGURA 3840
#define VIDEO_ALTURA 2160
#define VIDEO_FPS 30

/* O plano Y (brilho) tem um byte por pixel. */
#define VIDEO_BYTES_Y (VIDEO_LARGURA * VIDEO_ALTURA) /* 8.294.400 */

/* No 4:2:0 cada plano de cor (U e V) guarda um valor para cada bloco de 2x2
 * pixels, logo ocupa um quarto do plano Y. */
#define VIDEO_BYTES_UV (VIDEO_BYTES_Y / 4) /* 2.073.600 */

/* Um quadro é o plano Y seguido dos planos U e V, ou seja, 1,5 byte por pixel. */
#define VIDEO_BYTES_QUADRO (VIDEO_BYTES_Y + 2 * VIDEO_BYTES_UV) /* 12.441.600 */

/* Cada tItem da árvore guarda 1024 bytes do vídeo. */
#define VIDEO_BYTES_CHAVE 1024

/* Como a divisão é exata, cada quadro ocupa um número inteiro de chaves e,
 * assim, o quadro f corresponde às chaves de f*12150 até f*12150 + 12149. */
#define VIDEO_CHAVES_QUADRO (VIDEO_BYTES_QUADRO / VIDEO_BYTES_CHAVE) /* 12.150 */

#endif
