#ifndef VIDEO_H
#define VIDEO_H

/* Parâmetros fixos do vídeo armazenado (enunciado): yuv420p 3840x2160 @ 30 fps */
#define VIDEO_LARGURA 3840
#define VIDEO_ALTURA 2160
#define VIDEO_FPS 30

#define VIDEO_BYTES_Y (VIDEO_LARGURA * VIDEO_ALTURA)          /* 8.294.400 */
#define VIDEO_BYTES_UV (VIDEO_BYTES_Y / 4)                    /* 2.073.600 */
#define VIDEO_BYTES_QUADRO (VIDEO_BYTES_Y + 2 * VIDEO_BYTES_UV) /* 12.441.600 */

#define VIDEO_BYTES_CHAVE 1024
#define VIDEO_CHAVES_QUADRO (VIDEO_BYTES_QUADRO / VIDEO_BYTES_CHAVE) /* 12.150 */

#endif
