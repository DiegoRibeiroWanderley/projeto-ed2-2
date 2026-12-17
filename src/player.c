/* Player de vídeo yuv420p 4K que lê os quadros diretamente da árvore B+.
 *
 * Ele foi construído a partir do yuv420p_player_sdl.c do professor. A estrutura
 * é a mesma (abrir a SDL, tratar eventos e enviar o quadro para a textura),
 * porém o fread() do arquivo .yuv foi trocado por quadros_obter(), que busca
 * os bytes na árvore. Além disso, foram acrescentados controles de reprodução,
 * filtros, exportação de quadros e um painel no título da janela.
 *
 * Uso: player <arquivo.dat> <raiz.dat> [slots_cache]
 */
#include "filtros.h"
#include "quadros.h"
#include "video.h"

#include <SDL2/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Velocidades disponíveis nas teclas + e -. O player guarda apenas o índice
 * da velocidade atual, e por isso começa no índice 2, que corresponde a 1x. */
static const double VELOCIDADES[] = {0.25, 0.5, 1.0, 1.5, 2.0, 4.0};
#define NVEL ((int)(sizeof VELOCIDADES / sizeof VELOCIDADES[0]))
#define VEL_NORMAL 2

static void ajuda(void)
{
    puts("Controles:\n"
         "  Espaco       pausa / continua\n"
         "  <- / ->      pausado: 1 quadro | tocando: -1 s / +1 s\n"
         "  Home / End   inicio / fim\n"
         "  R            reproducao reversa\n"
         "  + / -        velocidade (0.25x .. 4x)\n"
         "  0..5         filtro: nenhum, cinza, negativo, sepia, brilho, contraste\n"
         "  S            salva o quadro exibido como quadro_NNNN.ppm\n"
         "  L            liga/desliga repeticao (loop)\n"
         "  F            tela cheia\n"
         "  Q / Esc      sair");
}

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 4) {
        fprintf(stderr, "Uso: %s <arquivo.dat> <raiz.dat> [slots_cache]\n", argv[0]);
        return 1;
    }
    /* Cada slot do cache guarda um quadro de 12,4 MB, logo 16 slots ocupam
     * cerca de 200 MB. Com menos de 2 o cache não teria utilidade. */
    int nslots = argc == 4 ? atoi(argv[3]) : 16;
    if (nslots < 2)
        nslots = 2;

    /* Abre a árvore e, ao mesmo tempo, descobre quantos quadros existem. */
    Quadros q;
    printf("Abrindo arvore B+ e procurando a ultima chave...\n");
    if (!quadros_abrir(&q, argv[1], argv[2], nslots)) {
        fprintf(stderr, "Falha ao abrir a arvore ou alocar o cache.\n");
        return 1;
    }
    printf("Raiz: no %d | %ld chaves | %d quadros (%.1f s) | cache: %d quadros (%.0f MB)\n",
           q.arv.raiz, q.total_chaves, q.nquadros, (double)q.nquadros / VIDEO_FPS,
           nslots, nslots * (double)VIDEO_BYTES_QUADRO / 1e6);
    ajuda();

    /* O filtro escreve num buffer separado, porque o quadro original está no
     * cache e precisa continuar intacto. */
    uint8_t *filtrado = malloc(VIDEO_BYTES_QUADRO);
    if (!filtrado || SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "Falha na inicializacao: %s\n", SDL_GetError());
        quadros_fechar(&q);
        return 1;
    }

    /* A janela abre em 1280x720 para caber na tela, enquanto a textura tem o
     * tamanho real do vídeo. Quem reduz a imagem é a própria SDL, na placa de
     * vídeo. O formato IYUV é exatamente o yuv420p planar, portanto os bytes
     * da árvore podem ir para a textura sem conversão. */
    SDL_Window *janela = SDL_CreateWindow("Player B+", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, 1280, 720,
                                          SDL_WINDOW_RESIZABLE);
    SDL_Renderer *rend = janela
        ? SDL_CreateRenderer(janela, -1, SDL_RENDERER_ACCELERATED) : NULL;
    SDL_Texture *tex = rend
        ? SDL_CreateTexture(rend, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING,
                            VIDEO_LARGURA, VIDEO_ALTURA) : NULL;
    if (!tex) {
        fprintf(stderr, "SDL falhou: %s\n", SDL_GetError());
        SDL_Quit();
        quadros_fechar(&q);
        return 1;
    }
    /* Mantém a proporção 16:9 mesmo se a janela for redimensionada. */
    SDL_RenderSetLogicalSize(rend, VIDEO_LARGURA, VIDEO_ALTURA);

    /* Estado da reprodução. A posição é medida em quadros, mas é um double
     * porque em 0,25x, por exemplo, ela avança só um quarto de quadro a cada
     * quadro de tempo. O quadro mostrado é a parte inteira dela. */
    double posicao = 0.0;
    int exibido = -1;       /* quadro que está na textura agora, -1 no início */
    int pausado = 0, reverso = 0, loop = 1, tela_cheia = 0;
    int vel = VEL_NORMAL;
    Filtro filtro = FILTRO_NENHUM, filtro_exibido = FILTRO_NENHUM;
    int rodando = 1;

    /* Relógio de alta precisão da SDL. A frequência diz quantos "tiques"
     * existem em um segundo, então tiques / freq dá o tempo em segundos. */
    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 t_ant = SDL_GetPerformanceCounter();
    Uint64 t_hud = t_ant;
    int quadros_desde_hud = 0;
    double fps_real = 0.0;

    while (rodando) {
        /* Trata todas as teclas pressionadas desde a última volta do laço. */
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                rodando = 0;
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode k = ev.key.keysym.sym;
                switch (k) {
                case SDLK_ESCAPE:
                case SDLK_q: rodando = 0; break;
                case SDLK_SPACE: pausado = !pausado; break;
                /* Pausado, as setas andam um quadro. Tocando, andam um
                 * segundo, que corresponde a VIDEO_FPS quadros. */
                case SDLK_RIGHT: posicao += pausado ? 1 : VIDEO_FPS; break;
                case SDLK_LEFT: posicao -= pausado ? 1 : VIDEO_FPS; break;
                case SDLK_HOME: posicao = 0; break;
                case SDLK_END: posicao = q.nquadros - 1; break;
                case SDLK_r: reverso = !reverso; break;
                case SDLK_l: loop = !loop; break;
                case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS:
                    if (vel < NVEL - 1) vel++;
                    break;
                case SDLK_MINUS: case SDLK_KP_MINUS:
                    if (vel > 0) vel--;
                    break;
                case SDLK_f:
                    tela_cheia = !tela_cheia;
                    SDL_SetWindowFullscreen(janela,
                        tela_cheia ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                    break;
                case SDLK_s:
                    /* Salva o que está na tela, isto é, já com o filtro. */
                    if (exibido >= 0) {
                        char nome[64];
                        snprintf(nome, sizeof nome, "quadro_%04d.ppm", exibido);
                        printf(exportar_ppm(filtrado, nome) ? "Salvo %s\n"
                                                            : "Erro ao salvar %s\n",
                               nome);
                    }
                    break;
                default:
                    /* As teclas 0 a 5 escolhem o filtro, aproveitando que
                     * a ordem do enum Filtro é a mesma das teclas. */
                    if (k >= SDLK_0 && k < SDLK_0 + FILTRO_TOTAL)
                        filtro = (Filtro)(k - SDLK_0);
                }
            }
        }

        /* Avança a posição conforme o tempo real que passou, e não um quadro
         * por volta do laço. Dessa forma o vídeo dura sempre o tempo certo e,
         * se a leitura do disco atrasar, alguns quadros são pulados em vez
         * de o vídeo ficar em câmera lenta. */
        Uint64 t = SDL_GetPerformanceCounter();
        double dt = (double)(t - t_ant) / (double)freq;
        t_ant = t;
        if (!pausado)
            posicao += (reverso ? -1 : 1) * dt * VIDEO_FPS * VELOCIDADES[vel];

        /* Ao passar do fim (ou do início, na reprodução reversa), o vídeo
         * recomeça se o loop estiver ligado. Senão, para no último quadro. */
        if (posicao >= q.nquadros) {
            if (loop && !pausado) posicao = 0;
            else { posicao = q.nquadros - 1; if (!pausado) pausado = 1; }
        } else if (posicao < 0) {
            if (loop && !pausado) posicao = q.nquadros - 1;
            else { posicao = 0; if (!pausado) pausado = 1; }
        }

        /* Só busca um quadro novo quando ele mudou ou quando o filtro mudou.
         * Assim, em pausa, nada é lido nem processado. */
        int alvo = (int)posicao;
        if (alvo != exibido || filtro != filtro_exibido) {
            const uint8_t *quadro = quadros_obter(&q, alvo);
            if (!quadro) {
                fprintf(stderr, "Erro ao ler o quadro %d da arvore.\n", alvo);
                break;
            }
            filtro_aplicar(filtro, quadro, filtrado);

            /* Envia os três planos para a textura. U e V começam logo depois
             * de Y e, como têm metade da largura, cada linha deles tem
             * VIDEO_LARGURA / 2 bytes. */
            SDL_UpdateYUVTexture(tex, NULL,
                                 filtrado, VIDEO_LARGURA,
                                 filtrado + VIDEO_BYTES_Y, VIDEO_LARGURA / 2,
                                 filtrado + VIDEO_BYTES_Y + VIDEO_BYTES_UV,
                                 VIDEO_LARGURA / 2);
            exibido = alvo;
            filtro_exibido = filtro;
            quadros_desde_hud++;
        }

        /* Desenha a textura na janela. */
        SDL_RenderClear(rend);
        SDL_RenderCopy(rend, tex, NULL, NULL);
        SDL_RenderPresent(rend);

        /* Atualiza o painel do título 4 vezes por segundo. O fps real é a
         * quantidade de quadros trocados dividida pelo tempo desde a última
         * atualização. */
        double desde_hud = (double)(SDL_GetPerformanceCounter() - t_hud) / (double)freq;
        if (desde_hud >= 0.25) {
            fps_real = quadros_desde_hud / desde_hud;
            quadros_desde_hud = 0;
            t_hud = SDL_GetPerformanceCounter();
            long total = q.acertos + q.faltas;
            char titulo[256];
            snprintf(titulo, sizeof titulo,
                     "quadro %d/%d | %02d:%04.1f | %.2gx%s%s | filtro: %s | %.1f fps"
                     " | cache %.0f%% | buscas na arvore: %ld",
                     exibido + 1, q.nquadros,
                     (int)(exibido / VIDEO_FPS) / 60,
                     fmod((double)exibido / VIDEO_FPS, 60.0),
                     VELOCIDADES[vel], reverso ? " rev" : "",
                     pausado ? " | PAUSA" : (loop ? "" : " | sem loop"),
                     filtro_nome(filtro), pausado ? 0.0 : fps_real,
                     total ? 100.0 * q.acertos / total : 0.0, q.buscas_arvore);
            SDL_SetWindowTitle(janela, titulo);
        }

        if (pausado)
            SDL_Delay(10); /* em pausa, espera um pouco para não ocupar a CPU */
    }

    /* Estatísticas finais, úteis para o relatório. */
    printf("Cache: %ld acertos, %ld faltas | buscas raiz->folha: %ld | "
           "colisoes no indice: %ld\n",
           q.acertos, q.faltas, q.buscas_arvore, q.indice.colisoes);

    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(rend);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    free(filtrado);
    quadros_fechar(&q);
    return 0;
}
