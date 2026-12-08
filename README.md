# Recuperação de vídeo sem compressão em Árvore B+

## Descrição (texto de entrega)

A aplicação recupera e reproduz um vídeo yuv420p 3840×2160 a 30 fps gravado em uma árvore B+ em disco
(`arquivo.dat` + `raizABM.dat`), na qual cada item guarda 1024 bytes do vídeo com chaves sequenciais
a partir de 0. O programa `recuperar` reconstrói o arquivo `.yuv` buscando as chaves 0, 1, 2… com
`bmais_buscar` (3.645.000 chaves, 300 quadros). Um modo `--rapido` localiza o início de cada quadro e
percorre as folhas pela lista encadeada (`proxima`) da B+, lendo cada folha uma só vez. Os dois modos
geram arquivos idênticos e o rápido é cerca de 4× mais veloz. Como cada quadro tem exatamente 12.150
chaves, o quadro *f* corresponde ao intervalo de chaves `[f·12150, f·12150+12149]`, e o número total de
quadros é descoberto com uma busca exponencial seguida de busca binária pela última chave existente.

O `player` usa a SDL2 (textura IYUV) e lê os bytes direto da árvore, sem arquivo intermediário. Ele
usa duas tabelas de dispersão próprias, com encadeamento separado e função multiplicativa de Knuth. A
primeira é um **índice quadro → (folha, posição)**: na primeira vez que um quadro é pedido, desce da
raiz até a folha, e depois o acesso é O(1). A segunda é um **cache LRU de quadros**: uma tabela
quadro → slot combinada com uma lista duplamente encadeada, o que acelera pausa, quadro a quadro, troca
de filtro e retrocesso. O relógio é baseado em tempo real, então o player descarta quadros se o disco
não acompanhar. Funcionalidades: pausa, avanço e retrocesso por quadro ou por segundo, reprodução
reversa, velocidades de 0,25× a 4×, loop, tela cheia, filtros sobre os planos YUV (cinza, negativo,
sépia, brilho e contraste), exportação do quadro exibido em PPM (conversão BT.601) e um painel no título
da janela com quadro, tempo, fps real, taxa de acerto do cache e número de buscas na árvore.

## Compilar

```
sudo apt install libsdl2-dev     # uma vez
make                             # gera ./recuperar e ./player
```

## Usar

```
./recuperar arquivo.dat raizABM.dat recuperado.yuv            # bmais_buscar chave a chave
./recuperar --rapido arquivo.dat raizABM.dat recuperado.yuv   # encadeamento das folhas
./player arquivo.dat raizABM.dat [slots_cache=16]
```

A árvore é aberta somente para leitura (`bmais_abrir_leitura`), então `arquivo.dat` nunca é alterado.

| Tecla | Ação |
|---|---|
| Espaço | pausa / continua |
| ← / → | pausado: 1 quadro; tocando: −1 s / +1 s |
| Home / End | início / fim |
| R | reprodução reversa |
| + / − | velocidade 0,25× … 4× |
| 0–5 | filtro: nenhum, cinza, negativo, sépia, brilho, contraste |
| S | salva o quadro exibido em `quadro_NNNN.ppm` |
| L | loop |
| F | tela cheia |
| Q / Esc | sair |

## Arquivos

| Arquivo | Conteúdo |
|---|---|
| `src/bmais.c/.h`, `src/pilha.c/.h` | Árvore B+ do professor + extensão marcada no fim (`bmais_abrir_leitura`, `bmais_localizar`, `bmais_ler_sequencia`) |
| `src/video.h` | Constantes do vídeo (resolução, bytes por quadro, chaves por quadro) |
| `src/recuperar.c` | Recuperação do `.yuv` |
| `src/hash.c/.h` | Tabela de dispersão |
| `src/quadros.c/.h` | Fonte de quadros: cache LRU → índice hash → B+ |
| `src/filtros.c/.h` | Filtros YUV e exportação PPM |
| `src/player.c` | Player SDL2 |

## Medições (Linux, NVMe, 7 GB RAM)

- `recuperar` (bmais_buscar): 89 s. `recuperar --rapido`: 23 s. Saídas idênticas (`cmp`).
- Leitura de um quadro da árvore no player: cerca de 16 ms (até ~60 quadros/s), suficiente para 30 fps.
