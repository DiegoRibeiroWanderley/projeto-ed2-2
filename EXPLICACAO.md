# Explicação completa do código

Este documento explica, função por função, tudo o que os programas `recuperar` e `player` executam.
Ele parte dos dados (o que está no disco), sobe pela árvore B+, passa pela tabela de dispersão e pela
fonte de quadros e termina nos dois programas. Os números usados nos exemplos são reais: saíram do
`arquivo.dat` deste trabalho.

---

## Sumário

1. [Mapa dos arquivos e dependências](#1-mapa-dos-arquivos-e-dependências)
2. [Os dados no disco](#2-os-dados-no-disco)
3. [`video.h`: as constantes do vídeo](#3-videoh-as-constantes-do-vídeo)
4. [`bmais.h` e `bmais.c`: a árvore B+](#4-bmaish-e-bmaisc-a-árvore-b)
5. [`pilha.h` e `pilha.c`: a pilha do caminho](#5-pilhah-e-pilhac-a-pilha-do-caminho)
6. [`hash.h` e `hash.c`: a tabela de dispersão](#6-hashh-e-hashc-a-tabela-de-dispersão)
7. [`quadros.h` e `quadros.c`: a fonte de quadros](#7-quadrosh-e-quadrosc-a-fonte-de-quadros)
8. [`filtros.h` e `filtros.c`: filtros e exportação](#8-filtrosh-e-filtrosc-filtros-e-exportação)
9. [`recuperar.c`: o programa de recuperação](#9-recuperarc-o-programa-de-recuperação)
10. [`player.c`: o player](#10-playerc-o-player)
11. [Funções da SDL usadas](#11-funções-da-sdl-usadas)
12. [`Makefile`: como tudo é compilado](#12-makefile-como-tudo-é-compilado)
13. [Fluxos completos, do teclado ao disco](#13-fluxos-completos-do-teclado-ao-disco)

---

## 1. Mapa dos arquivos e dependências

### 1.1 Quem inclui quem (`#include`)

Uma seta `A → B` quer dizer "A inclui B", ou seja, A usa algo declarado em B.

```mermaid
graph TD
    player.c --> quadros.h
    player.c --> filtros.h
    player.c --> video.h
    player.c --> SDL2["SDL2 (biblioteca externa)"]

    recuperar.c --> bmais.h
    recuperar.c --> video.h

    quadros.c --> quadros.h
    quadros.c --> video.h
    quadros.h --> bmais.h
    quadros.h --> hash.h

    filtros.c --> filtros.h
    filtros.c --> video.h

    hash.c --> hash.h

    bmais.c --> bmais.h
    bmais.c --> pilha.h
    pilha.c --> pilha.h
```

A mesma informação em texto, para ler no terminal:

```
player.c ─────┬──▶ quadros.h ──┬──▶ bmais.h
              │                └──▶ hash.h
              ├──▶ filtros.h
              ├──▶ video.h
              └──▶ SDL2 (biblioteca externa)

recuperar.c ──┬──▶ bmais.h
              └──▶ video.h

quadros.c ────┬──▶ quadros.h   (e, por meio dele, bmais.h e hash.h)
              └──▶ video.h

filtros.c ────┬──▶ filtros.h
              └──▶ video.h

hash.c ───────────▶ hash.h

bmais.c ──────┬──▶ bmais.h
              └──▶ pilha.h

pilha.c ──────────▶ pilha.h
```

E os executáveis, montados pelo `Makefile` a partir dos `.c`:

```
recuperar  =  recuperar.c + bmais.c + pilha.c
player     =  player.c + quadros.c + hash.c + filtros.c + bmais.c + pilha.c + SDL2
```

Observações:

- **`video.h` e `bmais.h` são a base.** Quase tudo depende deles, enquanto eles não dependem de nada do projeto.
- **`recuperar.c` não usa o cache nem o hash.** Ele conversa direto com a árvore, porque só precisa ler tudo em ordem.
- **`player.c` não conversa com a árvore.** Ele só conhece `quadros.h`, e é o `quadros.c` que fala com a árvore. Essa separação deixa o player simples: ele pede "o quadro f" e não sabe de onde os bytes vêm.
- **`pilha` só é usada por `bmais.c`**, e apenas na inserção e na remoção, que os nossos programas não chamam. Mesmo assim ela é compilada, porque `bmais.c` faz parte do mesmo arquivo-fonte.

### 1.2 Quem chama quem (em tempo de execução)

```mermaid
graph LR
    subgraph player
        PM[main] --> QA[quadros_abrir]
        PM --> QO[quadros_obter]
        PM --> FA[filtro_aplicar]
        PM --> EP[exportar_ppm]
        PM --> FN[filtro_nome]
        PM --> QF[quadros_fechar]
    end
    subgraph quadros.c
        QA --> BAL[bmais_abrir_leitura]
        QA --> UC[ultima_chave]
        QA --> HC[hash_criar]
        UC --> BB[bmais_buscar]
        QO --> HB[hash_buscar]
        QO --> LPF[lru_para_frente]
        QO --> LQ[localizar_quadro]
        QO --> HR[hash_remover]
        QO --> HI[hash_inserir]
        QO --> BLS[bmais_ler_sequencia]
        LQ --> HB
        LQ --> BLOC[bmais_localizar]
        LQ --> HI
        QF --> HD[hash_destruir]
        QF --> BF[bmais_fechar]
    end
    subgraph bmais.c
        BB --> LN[ler_no]
        BLOC --> LN
        BLS --> LN
        LN --> POS[posicao]
    end
    subgraph hash.c
        HB --> DIS[dispersar]
        HI --> DIS
        HI --> RED[redimensionar]
        HR --> DIS
    end
```

E o `recuperar`:

```
recuperar: main
  ├─ bmais_abrir_leitura
  ├─ modo normal:  recuperar_buscando ──▶ bmais_buscar ──▶ ler_no ──▶ posicao
  ├─ modo rápido:  recuperar_rapido ──┬─▶ bmais_localizar ──▶ ler_no
  │                                   └─▶ bmais_ler_sequencia ──▶ ler_no
  ├─ progresso ──▶ agora
  └─ bmais_fechar
```

### 1.3 Camadas

Outra forma de ver o projeto é em camadas. Cada camada só usa a de baixo:

```
┌──────────────────────────────────────────────────────────┐
│  Programas      player.c                recuperar.c      │
├──────────────────────────────────────────┐               │
│  Serviços       quadros.c    filtros.c   │               │
├──────────────────────────────────────────┤               │
│  Estruturas     hash.c       bmais.c (+ pilha.c)  ◀──────┘
├──────────────────────────────────────────────────────────┤
│  Disco          arquivo.dat              raizABM.dat     │
└──────────────────────────────────────────────────────────┘
```

---

## 2. Os dados no disco

Antes do código, é preciso entender o que ele lê.

### 2.1 `raizABM.dat`

São só 4 bytes: um `int` com o número do nó raiz. No nosso caso, `ba 14 00 00`, que é 5306 (o processador
guarda o byte menos significativo primeiro, o chamado *little-endian*). Ele fica num arquivo separado
porque a raiz muda de lugar sempre que se divide.

### 2.2 `arquivo.dat`

É uma sequência de 72.899 nós (`tNo`), cada um com exatamente 104.016 bytes. O nó *k* começa no byte
`k × 104.016`. Os nós aparecem na **ordem em que foram criados**, e não na ordem da árvore. A ordem
lógica só aparece seguindo os ponteiros `filhos[]` e `proxima`.

Formato de um nó:

```
byte      0  eh_folha (1 byte) + 3 bytes de preenchimento
byte      4  n          quantos itens (folha) ou separadoras (interno) valem
byte      8  proxima    número da próxima folha, ou -1
byte     12  chaves[100]          400 bytes, usados só por nós internos
byte    412  itens[100]           100 × 1032 bytes, usados só por folhas
byte 103612  filhos[101]          404 bytes, usados só por nós internos
byte 104016  (começa o próximo nó)
```

Cada `tItem` dentro de `itens[]`:

```
+0     chave           4 bytes
+4     dados[1024]     o pedaço do vídeo
+1028  tamanhoDados    4 bytes (sempre 1024 aqui)
```

### 2.3 A forma da árvore

```
nível 0   1 nó       raiz 5306, com 27 filhos
nível 1   27 nós     ~50 filhos cada
nível 2   ~1.400     ~50 filhos cada
nível 3   71.470     folhas, 51 itens cada (a última tem 81)
```

Total: 71.470 folhas + 1.429 nós internos = 72.899 nós, que guardam 3.645.000 chaves.

---

## 3. `video.h`: as constantes do vídeo

Não tem funções, só `#define`s. Todo o resto do projeto usa estes números.

| Constante | Valor | De onde vem |
|---|---|---|
| `VIDEO_LARGURA` | 3840 | enunciado |
| `VIDEO_ALTURA` | 2160 | enunciado |
| `VIDEO_FPS` | 30 | enunciado |
| `VIDEO_BYTES_Y` | 8.294.400 | 3840 × 2160, 1 byte de brilho por pixel |
| `VIDEO_BYTES_UV` | 2.073.600 | um quarto do Y, porque no 4:2:0 cada bloco 2×2 compartilha a cor |
| `VIDEO_BYTES_QUADRO` | 12.441.600 | Y + U + V |
| `VIDEO_BYTES_CHAVE` | 1024 | tamanho de `tItem.dados` |
| `VIDEO_CHAVES_QUADRO` | 12.150 | 12.441.600 ÷ 1024, divisão exata |

A constante mais importante é `VIDEO_CHAVES_QUADRO`: o quadro `f` ocupa as chaves de `f × 12150` até
`f × 12150 + 12149`. É com ela que o programa sabe onde um quadro começa e termina, já que nada no
arquivo marca isso.

Layout de um quadro na memória:

```
0                     8.294.400        10.368.000        12.441.600
├──────── Y ──────────┼────── U ───────┼────── V ────────┤
   brilho, 3840×2160     cor, 1920×1080   cor, 1920×1080
```

---

## 4. `bmais.h` e `bmais.c`: a árvore B+

O código da árvore é do professor. No fim do `bmais.c` estão as três funções que acrescentamos.

### 4.1 Os tipos

**`tItem`** (público, em `bmais.h`): uma entrada de folha, com chave e 1 KB de dados.

**`BMais`** (público): a "alça" da árvore aberta. **Não é a árvore em memória**, que continua no disco.

```c
typedef struct {
    FILE *dados;           // arquivo.dat aberto
    FILE *arquivo_raiz;    // raizABM.dat aberto (NULL na nossa versão só de leitura)
    char nome_dados[260];  // nome do arquivo, usado por bmais_limpar
    int raiz;              // número do nó raiz (5306)
} BMais;
```

**`tNo`** (privado, só em `bmais.c`): o nó, explicado na seção 2.2. Ele é privado porque quem usa a
árvore não precisa conhecer o formato interno. Isso se chama **encapsulamento**, e é por isso que as
nossas funções que mexem em nós precisaram ser escritas dentro do `bmais.c`.

**`NULO`**: vale −1 e significa "nenhum nó".

### 4.2 `posicao(numero)`

```c
static long posicao(int numero)
{
    return (long)numero * sizeof(tNo);
}
```

- **Entra:** o número de um nó.
- **Sai:** o byte do arquivo onde ele começa.
- **Como:** multiplica pelo tamanho do nó. Funciona porque todos os nós têm o mesmo tamanho.
- **Por que o `(long)`:** 72.898 × 104.016 dá cerca de 7,5 bilhões, valor que não cabe num `int` (máximo de cerca de 2,1 bilhões). Sem a conversão, a conta transbordaria e o `fseek` iria para o lugar errado.
- **Exemplo:** `posicao(5306)` = 551.908.896.

### 4.3 `ler_no(a, numero, p)`

```c
static bool ler_no(BMais *a, int numero, tNo *p)
{
    return numero != NULO
        && fseek(a->dados, posicao(numero), SEEK_SET) == 0
        && fread(p, sizeof *p, 1, a->dados) == 1;
}
```

- **Entra:** a árvore, o número do nó e onde guardar o resultado.
- **Sai:** `true` se o nó foi lido inteiro em `*p`, e `false` caso contrário.
- **Passo a passo:**
  1. Se `numero` é −1, não há nó, e devolve `false`.
  2. `fseek` move o "cursor" do arquivo para `posicao(numero)`, contando do início (`SEEK_SET`).
  3. `fread` lê `sizeof *p` bytes (104.016), uma vez, direto para dentro da struct. Como o arquivo é a memória das structs gravada com `fwrite`, os bytes caem nos campos certos sem conversão.
- **Curto-circuito:** o `&&` para no primeiro teste falso, então, se o `fseek` falhar, o `fread` nem é tentado.
- **Importância:** é a **única** função que lê o disco. O custo de qualquer operação da árvore é, na prática, quantas vezes ela chama `ler_no`.
- **Usada por:** `bmais_buscar`, `bmais_localizar`, `bmais_ler_sequencia` (e `procurar_folha`, na inserção e remoção).

### 4.4 `bmais_buscar(a, chave, item)`

```c
bool bmais_buscar(BMais *a, int chave, tItem *item)
{
    tNo noAtual;
    int posAtual = a->raiz;

    while (ler_no(a, posAtual, &noAtual)) {
        int teto = 0;
        if (noAtual.eh_folha) {
            while (teto < noAtual.n && noAtual.itens[teto].chave < chave)
                teto++;
            if (teto < noAtual.n && noAtual.itens[teto].chave == chave) {
                if (item)
                    *item = noAtual.itens[teto];
                return true;
            }
            return false;
        }
        while (teto < noAtual.n && chave >= noAtual.chaves[teto])
            teto++;
        posAtual = noAtual.filhos[teto];
    }
    return false;
}
```

- **Entra:** a árvore, a chave procurada e onde copiar o item (pode ser `NULL` quando só se quer saber se a chave existe).
- **Sai:** `true` se achou, com o item copiado em `*item`.
- **Passo a passo:**
  1. Começa pela raiz (`a->raiz`).
  2. Lê o nó atual.
  3. **Se é nó interno:** conta quantas separadoras são menores ou iguais à chave (`teto`). Essa contagem é o índice do filho certo, porque `filhos[i]` guarda as chaves entre `chaves[i-1]` e `chaves[i]`. Desce para `filhos[teto]` e volta ao passo 2.
  4. **Se é folha:** avança até o primeiro item com chave maior ou igual. Se for igual, achou. Caso contrário, a chave não existe.
- **Exemplo real, chave 300.000:**
  ```
  nó 5306: 265302 <= 300000 < 397953 → teto 2  → filhos[2]  = 7959
  nó 7959: 299115 <= 300000 < 301716 → teto 13 → filhos[13] = 6034
  nó 6034: 299982 <= 300000 < 300033 → teto 17 → filhos[17] = 6000
  nó 6000: folha, chaves 299982..300032 → itens[18]
  ```
- **Custo:** 4 chamadas a `ler_no` (uma por nível) para devolver 1 KB.
- **Usada por:** `recuperar_buscando` (uma vez por chave) e `ultima_chave` (cerca de 45 vezes).

### 4.5 `bmais_abrir_leitura(a, dados, raiz)` — nossa

- **Entra:** a struct a preencher e os nomes dos dois arquivos.
- **Sai:** `true` se tudo abriu, com `a->dados` aberto e `a->raiz` preenchido.
- **Passo a passo:**
  1. Confere se o nome cabe em `nome_dados` (260 caracteres) e o copia.
  2. Abre o `arquivo.dat` com `"rb"`, ou seja, só leitura e binário.
  3. Abre o `raizABM.dat`, lê o `int` da raiz e **fecha** o arquivo, porque não vamos mais escrever nele. Por isso `a->arquivo_raiz` fica `NULL`.
  4. Se algo falhar, fecha o que já tinha aberto e devolve `false`.
- **Por que existe:** a `bmais_abrir` original abre com `"r+b"` (leitura e escrita) e, se o arquivo não existir, cria um vazio com `"w+b"`. Um caminho errado ou um bug poderia estragar o arquivo de 7,6 GB. Com `"rb"` isso é impossível.

### 4.6 `bmais_localizar(a, chave, folha, pos)` — nossa

- **Entra:** a árvore, a chave e dois ponteiros para as respostas.
- **Sai:** `true` se achou, com `*folha` = número do nó folha e `*pos` = índice do item dentro dele.
- **Como:** é a mesma descida do `bmais_buscar`, mas no fim, em vez de copiar o item, devolve **onde** ele está. Os ponteiros servem para devolver dois valores ao mesmo tempo.
- **Exemplo:** `bmais_localizar(12150)` → folha 243, pos 12. É onde começa o quadro 1.
- **Por que existe:** para ler um quadro inteiro, não queremos um item, e sim o ponto de partida. A leitura em si fica com a `bmais_ler_sequencia`.
- **Usada por:** `recuperar_rapido` (uma vez por quadro) e `localizar_quadro` (uma vez por quadro novo no player).

### 4.7 `bmais_ler_sequencia(a, folha, pos, qtd, chave_inicial, dest)` — nossa

```c
static tNo no;
long total = 0;
int lidos = 0;

while (lidos < qtd) {
    if (!ler_no(a, folha, &no) || !no.eh_folha)
        return -1;
    for (; pos < no.n && lidos < qtd; pos++, lidos++) {
        const tItem *it = &no.itens[pos];
        if (chave_inicial >= 0 && it->chave != chave_inicial + lidos)
            return -1;
        memcpy(dest + total, it->dados, it->tamanhoDados);
        total += it->tamanhoDados;
    }
    folha = no.proxima;
    pos = 0;
    if (lidos < qtd && folha == NULO)
        return -1;
}
return total;
```

- **Entra:** o ponto de partida (`folha`, `pos`), quantos itens ler (`qtd`), a chave esperada no primeiro item e o buffer de destino.
- **Sai:** o total de bytes copiados, ou −1 em erro.
- **Passo a passo:**
  1. Lê a folha atual.
  2. Copia os itens a partir de `pos`, um atrás do outro, até **acabar a folha** (`pos < no.n`) ou **completar `qtd`** (`lidos < qtd`).
  3. Se acabou a folha, segue `proxima` e recomeça do `itens[0]` da próxima.
  4. Repete até ter `qtd` itens.
- **Não desce a árvore:** recebe o ponto de partida pronto, por isso sempre aparece em dupla com `bmais_localizar`.
- **Conferência:** se `chave_inicial >= 0`, cada item lido precisa ter a chave `chave_inicial + lidos`. Se não tiver, algo está errado (árvore corrompida ou ponto de partida errado), e a função devolve −1 em vez de entregar bytes errados.
- **Exemplo, quadro 1:**
  ```
  começa: folha 243, pos 12
  nó 243: copia itens[12..50]    (39 itens)
  segue proxima, copia itens[0..50] de cada folha (51 itens cada)
  ...
  nó 486: copia itens[0..23] e para, porque chegou a 12.150
  ```
- **Por que `static tNo no`:** um `tNo` tem cerca de 100 KB. Como variável local comum, ocuparia uma parte grande da pilha do programa. Como `static`, fica numa área fixa. A consequência é que a função não pode ser chamada por duas threads ao mesmo tempo, o que não acontece aqui.
- **Custo:** cerca de 239 leituras de folha por quadro, cada folha lida uma vez só.

### 4.8 `bmais_fechar(a)`

```c
void bmais_fechar(BMais *a)
{
    if (a->dados)
        fclose(a->dados);
    if (a->arquivo_raiz)
        fclose(a->arquivo_raiz);
    a->dados = a->arquivo_raiz = NULL;
}
```

Fecha os arquivos que estiverem abertos e zera os ponteiros. Os `if` existem porque a nossa versão
deixa `arquivo_raiz` como `NULL`, e chamar `fclose(NULL)` travaria o programa.

### 4.9 Funções do professor que **não** usamos, mas que explicam o arquivo

Elas não rodam nos nossos programas. Mesmo assim, foram elas que **criaram** o `arquivo.dat`, então
explicam por que ele tem o formato que tem.

- **`bmais_abrir`:** como a nossa, mas com permissão de escrita.
- **`bmais_limpar`:** apaga a árvore. Nunca a chamamos.
- **`procurar_folha`:** a mesma descida do `bmais_buscar`, mas para na folha e **empilha o caminho** (cada nó interno visitado e por qual filho desceu). Isso é necessário porque um nó não sabe quem é o pai dele: só tem ponteiros para baixo e para o lado.
- **`bmais_inserir`:** usa `procurar_folha`, insere o item em ordem na folha e, se a folha passar de 100 itens, divide-a em duas (50 e 51). A primeira chave da folha nova sobe para o pai pela `inserir_nos_pais`, que desempilha o caminho. Se o pai também encher, ele se divide e manda a chave do meio para o avô. Se a raiz se dividir, nasce uma raiz nova e a árvore ganha um nível.
- **`bmais_remover`** e as funções `corrigir_*`: remoção com empréstimo e fusão de nós.

Consequências visíveis no arquivo, todas causadas pela inserção em ordem crescente:

- **Folhas com 51 itens:** cada split deixa a metade esquerda com 51 e ela nunca mais recebe nada, porque as chaves seguintes são sempre maiores.
- **Nós internos intercalados entre as folhas:** o nó 2 é interno porque foi criado como raiz no primeiro split, logo depois do nó 1.
- **Pais com número maior que os filhos:** quando um nó interno se divide, a metade direita vai para um nó novo, no fim do arquivo, e leva filhos que já existiam. Por isso o nó 6034 é pai da folha 6000.
- **Raiz no nó 5306:** a última vez que a raiz se dividiu foi quando o arquivo tinha 5306 nós.

---

## 5. `pilha.h` e `pilha.c`: a pilha do caminho

Também é código do professor. É uma pilha de tamanho fixo (64 posições) de `Passo`, onde cada `Passo`
guarda `{pagina, filho}`: o número de um nó e por qual filho a descida passou. É usada só por
`procurar_folha`, `inserir_nos_pais` e pela remoção. Os nossos programas não a usam, mas ela é
compilada junto porque o `bmais.c` depende dela.

| Função | O que faz |
|---|---|
| `pilha_iniciar` | zera o tamanho |
| `pilha_vazia` | diz se o tamanho é 0 |
| `pilha_tamanho` | devolve o tamanho |
| `pilha_empilhar` | coloca um `Passo` no topo, se houver espaço |
| `pilha_desempilhar` | tira o `Passo` do topo |
| `pilha_item` | acessa a posição *i* sem desempilhar |

---

## 6. `hash.h` e `hash.c`: a tabela de dispersão

Uma tabela que associa uma chave `int` a um valor qualquer (`void *`). O `quadros.c` usa duas:

- o **índice**: número do quadro → `Local*` (folha e posição onde ele começa);
- o **mapa do cache**: número do quadro → `Slot*` (onde ele está na memória).

### 6.1 Os tipos

```c
typedef struct HashNo {
    int chave;
    void *valor;
    struct HashNo *prox;    // próximo elemento do mesmo balde
} HashNo;

typedef struct {
    HashNo **baldes;        // vetor de listas ligadas
    size_t capacidade;      // número de baldes, sempre potência de 2
    size_t tamanho;         // quantas chaves estão guardadas
    unsigned bits;          // log2(capacidade)
    long colisoes;          // quantas inserções caíram num balde ocupado
} Hash;
```

Desenho de uma tabela com 8 baldes:

```
baldes[0] → NULL
baldes[1] → [chave 7 | valor] → [chave 3 | valor] → NULL     ← colisão: duas chaves no mesmo balde
baldes[2] → NULL
baldes[3] → [chave 12 | valor] → NULL
...
```

Isso é o **encadeamento separado**: quando duas chaves caem no mesmo balde, as duas ficam na lista
daquele balde.

### 6.2 `dispersar(chave, bits)`

```c
return (size_t)(((uint32_t)chave * 2654435769u) >> (32 - bits));
```

- **Entra:** a chave e quantos bits o índice deve ter.
- **Sai:** o índice do balde, de 0 a `2^bits − 1`.
- **Como:** é o **método multiplicativo de Knuth**. Multiplica a chave por 2.654.435.769, que é 2³² dividido pela razão áurea (cerca de 1,618). A multiplicação é feita em 32 bits, então o que passa disso é descartado. Por fim, pega os `bits` bits mais altos do resultado (`>> (32 - bits)`).
- **Por que essa constante:** ela embaralha bem os bits, de modo que chaves vizinhas como 0, 1, 2, 3 caem em baldes distantes. Isso importa porque os números dos quadros são sequenciais. Uma função ingênua como `chave % capacidade` também funcionaria para chaves sequenciais, mas se comportaria mal com padrões como "só múltiplos de 16".
- **Por que capacidade potência de 2:** assim o índice é exatamente os `bits` bits mais altos, sem divisão.

### 6.3 `hash_criar(h, capacidade_inicial)`

1. Acha a menor potência de 2 que seja pelo menos `capacidade_inicial`, começando em 16 (`bits = 4`).
2. Aloca os baldes com `calloc`, que já os deixa todos `NULL`, ou seja, todas as listas vazias.
3. Zera `tamanho` e `colisoes`.

No player: o índice é criado com capacidade 300 → 512 baldes, e o mapa do cache com 32 → 32 baldes.

### 6.4 `hash_inserir(h, chave, valor)`

1. Calcula o balde com `dispersar`.
2. Percorre a lista do balde. Se a chave já existe, só troca o valor e termina.
3. Se a chave é nova e a tabela passaria de 75% de ocupação (`(tamanho + 1) × 4 > capacidade × 3`), chama `redimensionar` e recalcula o balde, porque a capacidade mudou.
4. Aloca um `HashNo`, conta colisão se o balde não estava vazio e **insere no início da lista**, que é O(1).

### 6.5 `redimensionar(h)`

1. Aloca um vetor com o dobro de baldes.
2. Para cada elemento de cada lista antiga, recalcula o balde com o novo número de bits e o **religa** no início da nova lista. Nada é copiado nem alocado de novo, só os ponteiros `prox` mudam.
3. Libera o vetor antigo.

Mantendo a ocupação abaixo de 75%, as listas ficam curtas e as operações são **O(1) em média**. No
player isso nunca dispara: o índice guarda no máximo 300 chaves em 512 baldes (59%).

### 6.6 `hash_buscar(h, chave)`

Calcula o balde e percorre só a lista dele. Devolve o valor ou `NULL`.

### 6.7 `hash_remover(h, chave)`

```c
HashNo **p = &h->baldes[dispersar(chave, h->bits)];
while (*p) {
    if ((*p)->chave == chave) {
        HashNo *no = *p;
        *p = no->prox;
        free(no);
        ...
```

Usa um ponteiro para ponteiro (`HashNo **p`): `p` aponta para "o campo que aponta para o elemento
atual", seja ele o próprio balde ou o `prox` do elemento anterior. Assim, remover é sempre
`*p = no->prox`, tanto no início quanto no meio da lista, sem tratar casos separados.

### 6.8 `hash_destruir(h)`

Libera todos os `HashNo` e o vetor de baldes. **Não** libera os valores, porque eles pertencem a quem
usa a tabela. É por isso que o `quadros_fechar` libera os `Local*` antes de destruir o índice.

---

## 7. `quadros.h` e `quadros.c`: a fonte de quadros

É a ponte entre o player e a árvore. O player só pede "o quadro f", e este módulo decide de onde
tirar os bytes, do jeito mais barato possível.

### 7.1 Os tipos

```c
typedef struct Slot {          // uma posição do cache
    int quadro;                // qual quadro está aqui, ou -1
    uint8_t *dados;            // 12.441.600 bytes
    struct Slot *ant, *prox;   // lista LRU
} Slot;

typedef struct { int folha, pos; } Local;   // onde um quadro começa na árvore

typedef struct {
    BMais arv;
    int nquadros;              // 300
    long total_chaves;         // 3.645.000
    Hash indice;               // quadro -> Local*
    Hash mapa_cache;           // quadro -> Slot*
    Slot *slots;               // vetor com os slots
    int nslots;                // 16 por padrão
    Slot *cabeca, *cauda;      // ponta "mais recente" e "mais antiga" da lista
    long acertos, faltas;      // estatísticas do cache
    long buscas_arvore;        // quantas descidas da raiz foram feitas
} Quadros;
```

### 7.2 O cache LRU

LRU significa *Least Recently Used*: quando o cache enche, sai o quadro **usado há mais tempo**. São
duas estruturas trabalhando juntas:

```
mapa_cache (hash):   quadro 150 → slot C     quadro 151 → slot A     quadro 149 → slot B
                                  │                        │                       │
lista LRU:   cabeça → [A: 151] ⇄ [C: 150] ⇄ [B: 149] ⇄ ... ⇄ [X: 37] ← cauda
             (mais recente)                                (próximo a sair)
```

- O **hash** responde "o quadro f está no cache? em qual slot?" em O(1).
- A **lista duplamente encadeada** mantém a ordem de uso. Mover um slot para a frente ou tirar da cauda é O(1), porque cada slot conhece o anterior e o seguinte.

Sozinho, nenhum dos dois resolveria: só com a lista, achar um quadro seria O(n), e só com o hash, não
daria para saber qual é o mais antigo.

**Quando o cache ajuda:** pausa com troca de filtro, quadro a quadro para trás, voltar 1 s e o
reverso lento. **Quando não ajuda:** reprodução contínua para a frente, porque cada quadro é usado
uma vez e só volta depois de 299 outros, quando já saiu do cache de 16.

### 7.3 `ultima_chave(arv)`

Descobre a maior chave da árvore. Como as chaves são 0, 1, 2… sem buracos, a pergunta "a chave k
existe?" é sim até certo ponto e não depois. Então dá para achar a fronteira assim:

1. **Busca exponencial:** testa 1, 2, 4, 8, 16… até a primeira que não existe. Aqui, 2²² = 4.194.304 não existe e 2²¹ = 2.097.152 existe. Isso dá um intervalo `[lo, hi]` com a resposta.
2. **Busca binária:** testa o meio do intervalo. Se existe, a resposta está na metade de cima, senão está na de baixo. Repete até `lo` e `hi` ficarem vizinhos. A resposta é `lo` = 3.644.999.

São cerca de 45 chamadas a `bmais_buscar` (com `item = NULL`, porque só importa se existe), em vez
de 3,6 milhões se testasse uma a uma.

### 7.4 `quadros_abrir(q, dados, raiz, nslots)`

1. Zera toda a struct (`*q = (Quadros){0}`). Isso é importante para o tratamento de erro.
2. Abre a árvore com `bmais_abrir_leitura`.
3. Calcula `total_chaves = ultima_chave + 1` e `nquadros = total_chaves / 12150` (300). A divisão inteira descarta um eventual quadro incompleto.
4. Cria as duas tabelas hash.
5. Aloca `nslots` slots, cada um com 12,4 MB, e os liga numa lista: `slots[0] ⇄ slots[1] ⇄ … ⇄ slots[15]`.
6. **Erro em qualquer passo:** pula para `erro:`, que chama `quadros_fechar`. Como tudo começou zerado, `quadros_fechar` sabe o que chegou a ser criado (ponteiros diferentes de `NULL`) e libera só isso. Esse é um uso clássico e aceito do `goto` em C.

### 7.5 `quadros_fechar(q)`

1. Libera os dados de cada slot e o vetor de slots.
2. Percorre o índice liberando os `Local*` (que este módulo alocou) e depois destrói a tabela.
3. Destrói o mapa do cache. Os valores dele apontam para slots, que já foram liberados no passo 1.
4. Fecha a árvore.

### 7.6 `lru_para_frente(q, s)`

Move o slot `s` para a cabeça da lista, marcando-o como o mais recente.

```
antes:   cabeça → A ⇄ B ⇄ [S] ⇄ C ← cauda
1. retira S, ligando B a C:      A ⇄ B ⇄ C
2. coloca S antes de A:     S ⇄ A ⇄ B ⇄ C
depois:  cabeça → S ⇄ A ⇄ B ⇄ C ← cauda
```

Se `s` era a cauda, a cauda passa a ser o anterior dele. Se já era a cabeça, não faz nada.

### 7.7 `localizar_quadro(q, f)`

1. Procura `f` no índice. Se está, devolve o `Local` guardado: **O(1), sem tocar no disco**.
2. Se não está, é a primeira vez que este quadro é pedido. Então desce a árvore com `bmais_localizar(f × 12150)`, incrementa `buscas_arvore` e guarda o resultado no índice.

É um índice **preguiçoso**: só é preenchido conforme os quadros são pedidos. Depois que o vídeo
passou uma vez inteiro, as 300 posições estão no índice e o player nunca mais desce a árvore. No
título da janela, o contador "buscas na árvore" para de subir em 300.

### 7.8 `quadros_obter(q, f)`: o coração do player

```
quadros_obter(f)
 │
 ├─ f fora de [0, 300)? ─────────────────────────────▶ NULL
 │
 ├─ 1. hash_buscar(mapa_cache, f)
 │     achou? ── acertos++, lru_para_frente ─────────▶ devolve os dados (sem disco)
 │
 ├─ faltas++
 ├─ 2. localizar_quadro(f) ──▶ (folha, pos)  (índice ou descida da árvore)
 │
 ├─ escolhe o slot da cauda (o mais antigo)
 │     se ele tinha um quadro, hash_remover(mapa_cache, esse quadro)
 │
 ├─ 3. bmais_ler_sequencia(folha, pos, 12150) ──▶ preenche o slot (~239 folhas lidas)
 │
 └─ hash_inserir(mapa_cache, f, slot), lru_para_frente ──▶ devolve os dados
```

O ponteiro devolvido aponta para **dentro do cache**. Por isso ele só é válido até que esse slot seja
reaproveitado por outro quadro. O player usa o ponteiro imediatamente (aplica o filtro, que copia
para outro buffer), então não há problema.

---

## 8. `filtros.h` e `filtros.c`: filtros e exportação

### 8.1 Por que filtrar em YUV

Em YUV o brilho (Y) e a cor (U, V) ficam separados. Assim:
- **tirar a cor** é só neutralizar U e V;
- **mexer no brilho** é só alterar Y.

Em RGB, as duas coisas exigiriam contas nos três canais de todos os pixels.

O valor **128** em U e V significa "sem cor". Abaixo de 128, U puxa para o amarelo e V para o verde.
Acima, U puxa para o azul e V para o vermelho.

### 8.2 `Filtro` (enum)

`FILTRO_NENHUM` = 0, `CINZA` = 1, `NEGATIVO` = 2, `SEPIA` = 3, `BRILHO` = 4, `CONTRASTE` = 5 e
`FILTRO_TOTAL` = 6. O último não é um filtro, só conta quantos existem. A ordem coincide com as teclas
0 a 5, e é isso que permite ao player fazer `filtro = tecla - SDLK_0`.

### 8.3 `filtro_nome(f)`

Devolve o nome do filtro para o título da janela, ou `"?"` se o valor for inválido.

### 8.4 `saturar(v)`

Limita um inteiro a 0..255. É necessária porque somar ou multiplicar pode passar dos limites de um
byte: sem ela, 250 + 40 = 290 viraria 34 ao ser guardado num `uint8_t`, e um pixel quase branco
ficaria quase preto.

### 8.5 `mapear_y(orig, dest, lut)`

Aplica uma **tabela de consulta** (LUT, *look-up table*) ao plano Y: `dest[i] = lut[orig[i]]`.

A ideia é que um byte só tem 256 valores possíveis. Então a conta do filtro é feita 256 vezes, para
montar a tabela, e depois cada um dos 8,3 milhões de pixels só **consulta** a tabela, em vez de
refazer a conta.

### 8.6 `filtro_aplicar(f, orig, dest)`

Escreve em `dest` o quadro `orig` com o filtro aplicado. O original **nunca** é alterado, porque está
no cache e pode ser mostrado de novo sem filtro.

| Filtro | Y (brilho) | U e V (cor) |
|---|---|---|
| nenhum | copia | copia |
| cinza | copia | todos = 128 (sem cor) |
| negativo | 255 − Y | 255 − U, 255 − V |
| sépia | copia | U = 114 (amarelado), V = 144 (avermelhado), iguais para todos os pixels |
| brilho | LUT: Y + 40, saturado | copia |
| contraste | LUT: (Y − 128) × 1,5 + 128, saturado | a mesma conta, o que deixa as cores mais vivas |

No contraste, a fórmula afasta os valores do meio: 100 vira 86 (mais escuro) e 200 vira 236 (mais
claro).

### 8.7 `exportar_ppm(quadro, caminho)`

Converte o quadro para RGB e grava como **PPM**, um dos formatos de imagem mais simples que existem:
um cabeçalho de texto seguido dos pixels.

```
P6               ← formato binário RGB
3840 2160        ← largura e altura
255              ← valor máximo
RGBRGBRGB...     ← 3 bytes por pixel, linha por linha
```

Para cada pixel `(x, y)`:
1. Pega `Y` na posição `y × 3840 + x`.
2. Pega `U` e `V` na posição `(y/2) × 1920 + x/2`, porque os planos de cor têm metade da resolução nos dois eixos, ou seja, 4 pixels vizinhos compartilham a mesma cor.
3. Subtrai 128 de U e V, para centralizar em zero.
4. Aplica a conversão **BT.601**:
   ```
   R = Y + 1,402 V
   G = Y − 0,344 U − 0,714 V
   B = Y + 1,772 U
   ```
   No código, os coeficientes foram multiplicados por 256 (359, 88, 183, 454), e o `>> 8` divide por 256 no final. Assim tudo é feito com inteiros, que é mais rápido.
5. Satura cada canal.

A imagem é montada **uma linha por vez** num buffer de 3840 × 3 bytes, em vez de alocar os 24 MB da
imagem inteira.

---

## 9. `recuperar.c`: o programa de recuperação

```
./recuperar [--rapido] arquivo.dat raizABM.dat saida.yuv
```

### 9.1 `agora()`

Devolve o tempo atual em segundos (com fração), usando `clock_gettime(CLOCK_MONOTONIC)`. O relógio
*monotônico* nunca anda para trás, mesmo que o horário do sistema seja ajustado, por isso é o certo
para medir durações.

### 9.2 `progresso(chaves, bytes, inicio)`

Escreve na saída de erro uma linha como
`3645000 chaves | 3732 MB | 300 quadros | 160.9 MB/s`. O `\r` no começo volta o cursor para o início
da linha sem pular para a próxima, então a linha é **sobrescrita** a cada chamada, como uma barra de
progresso. Usa `stderr` para não se misturar com o resumo final, que vai para `stdout`.

### 9.3 `recuperar_buscando(arv, out, bytes, ini)`: modo normal

```c
for (k = 0; bmais_buscar(arv, k, item); k++)
    fwrite(item->dados, 1, item->tamanhoDados, out);
```

- Busca as chaves 0, 1, 2… **cada uma a partir da raiz**.
- Para quando uma chave não existe, que é o fim do vídeo, já que não há buracos.
- O `tItem` é alocado com `malloc` porque tem mais de 1 KB.
- Atualiza o progresso a cada 20.000 chaves, porque fazer isso a cada chave deixaria o programa lento só por causa do terminal.
- **Custo:** 3.645.000 buscas × 4 nós. Cada folha é lida 51 vezes. Leva cerca de 89 s, e só não é muito pior porque o sistema operacional mantém os nós lidos recentemente em memória.
- É o que o enunciado pede: recuperar as chaves a partir da 0 usando a busca da árvore.

### 9.4 `recuperar_rapido(arv, out, bytes, ini)`: modo `--rapido`

```c
k = 0;
while (bmais_localizar(arv, k, &folha, &pos)) {
    n = bmais_ler_sequencia(arv, folha, pos, 12150, k, buf);
    fwrite(buf, 1, n, out);
    k += 12150;
}
```

- Para cada quadro: **uma** descida até a primeira chave dele e, depois, a leitura das 12.150 chaves pelo encadeamento das folhas.
- São 300 descidas, e cada folha é lida uma vez (a folha de fronteira entre dois quadros, duas vezes).
- **Último quadro incompleto:** se a `ler_sequencia` falhar porque faltam chaves, o código copia o que sobrou chave a chave com `bmais_buscar`. Neste vídeo isso não acontece, porque 3.645.000 é múltiplo exato de 12.150.
- **Custo:** cerca de 23 s. Gera um arquivo idêntico ao do modo normal.
- **Possível melhoria:** a segunda descida de cada quadro cai exatamente onde a leitura anterior parou. Se `ler_sequencia` devolvesse a folha e a posição finais, bastaria uma descida para o vídeo inteiro.

### 9.5 `main`

1. Verifica se o primeiro argumento é `--rapido`. A variável `rapido` vale 0 ou 1 e é usada para deslocar os índices dos outros argumentos (`argv[1 + rapido]`).
2. Abre a árvore só para leitura e o arquivo de saída.
3. Chama o modo escolhido e mede o tempo.
4. Mostra o resumo: chaves, bytes, quadros, duração do vídeo e tempo gasto. Se o tamanho não for múltiplo de um quadro, avisa, porque isso indicaria resolução errada ou arquivo corrompido.
5. Devolve 0 (sucesso) se recuperou alguma chave.

---

## 10. `player.c`: o player

```
./player arquivo.dat raizABM.dat [slots_cache]
```

### 10.1 Constantes

```c
static const double VELOCIDADES[] = {0.25, 0.5, 1.0, 1.5, 2.0, 4.0};
#define NVEL      6     // quantas velocidades existem (calculado com sizeof)
#define VEL_NORMAL 2    // índice do 1.0
```

O player guarda só o **índice** da velocidade (`vel`). As teclas + e − somam ou subtraem 1, dentro
dos limites.

### 10.2 `ajuda()`

Imprime a tabela de teclas no terminal ao iniciar.

### 10.3 `main`: preparação

1. **Argumentos:** exige 2 ou 3. O terceiro, opcional, é o tamanho do cache (padrão 16, mínimo 2).
2. **`quadros_abrir`:** abre a árvore, descobre os 300 quadros e aloca o cache. Mostra o resumo no terminal.
3. **Buffer `filtrado`:** 12,4 MB onde o filtro escreve. Fica separado porque o quadro original está no cache e não pode ser alterado.
4. **SDL:** `SDL_Init`, a janela de 1280×720 redimensionável, o renderizador e a **textura IYUV de 3840×2160**. A textura tem o tamanho real do vídeo, enquanto a janela é menor: a SDL reduz a imagem na placa de vídeo. IYUV é exatamente o formato yuv420p planar, então os bytes da árvore vão para a textura sem conversão.
5. **`SDL_RenderSetLogicalSize`:** mantém a proporção 16:9 com faixas pretas se a janela for redimensionada para outra proporção.

### 10.4 `main`: as variáveis de estado

| Variável | Significado |
|---|---|
| `posicao` (double) | onde o vídeo está, em quadros. É fracionária porque em 0,25× ela avança um quarto de quadro por quadro de tempo |
| `exibido` | qual quadro está na textura agora (−1 no início) |
| `pausado`, `reverso`, `loop`, `tela_cheia` | interruptores ligados e desligados pelas teclas |
| `vel` | índice em `VELOCIDADES` |
| `filtro`, `filtro_exibido` | o filtro escolhido e o que está na tela |
| `freq`, `t_ant` | relógio: tiques por segundo e o instante da volta anterior |
| `t_hud`, `quadros_desde_hud`, `fps_real` | para calcular o fps mostrado no título |

### 10.5 `main`: o laço principal

Cada volta do `while (rodando)` faz cinco coisas, sempre nesta ordem:

**1. Teclado.** `SDL_PollEvent` entrega cada evento pendente. O `switch` só **muda variáveis**, e
nenhuma tecla lê quadros:

| Tecla | Efeito na variável |
|---|---|
| Esc, Q, fechar janela | `rodando = 0` |
| Espaço | `pausado = !pausado` |
| → / ← | `posicao ± 1` se pausado, `± 30` (1 s) se tocando |
| Home / End | `posicao = 0` / `posicao = 299` |
| R | `reverso = !reverso` |
| L | `loop = !loop` |
| + / − | `vel ± 1` |
| F | `tela_cheia = !tela_cheia` e `SDL_SetWindowFullscreen` |
| 0 a 5 | `filtro = tecla − '0'` |
| S | `exportar_ppm(filtrado, "quadro_NNNN.ppm")`. Salva o que está na tela, já filtrado |

**2. Relógio.**

```c
dt = (t - t_ant) / freq;                     // segundos desde a volta anterior
posicao += (reverso ? -1 : 1) * dt * 30 * VELOCIDADES[vel];
```

A posição avança conforme o **tempo real**, e não um quadro por volta. Dessa forma o vídeo dura
sempre 10 s a 1×. Se uma leitura demorar, o próximo `dt` é maior e o player pula quadros, em vez de
o vídeo ficar em câmera lenta.

**3. Limites.** Se `posicao` passou de 300 ou ficou abaixo de 0: com loop, volta para a outra ponta.
Sem loop, para no último (ou primeiro) quadro e pausa.

**4. Mostrar o quadro.**

```c
alvo = (int)posicao;
if (alvo != exibido || filtro != filtro_exibido) {
    quadro = quadros_obter(&q, alvo);            // árvore, índice ou cache
    filtro_aplicar(filtro, quadro, filtrado);    // copia com filtro
    SDL_UpdateYUVTexture(tex, NULL,
        filtrado,                 3840,          // plano Y e bytes por linha
        filtrado + Y,             1920,          // plano U
        filtrado + Y + UV,        1920);         // plano V
}
```

Só trabalha quando o quadro ou o filtro mudou. Em pausa, sem trocar o filtro, nada é lido nem
processado. É **o único lugar do player que acessa a árvore**, e mesmo assim de forma indireta, por
`quadros_obter`.

**5. Desenhar e atualizar o painel.** `SDL_RenderClear` + `SDL_RenderCopy` + `SDL_RenderPresent`
mostram a textura. A cada 0,25 s o título da janela é reescrito:

```
quadro 123/300 | 00:04.1 | 1x | filtro: cinza | 29.8 fps | cache 12% | buscas na arvore: 123
```

- O tempo vem de `exibido / 30`: minutos com `/ 60` e segundos com `fmod(…, 60)`.
- O fps real é `quadros_desde_hud / tempo desde a última atualização`.
- O cache é `acertos / (acertos + faltas)`.

Em pausa, `SDL_Delay(10)` faz o laço esperar um pouco, para não ocupar 100% de um núcleo do processador sem necessidade.

### 10.6 `main`: encerramento

Imprime as estatísticas (acertos, faltas, descidas na árvore, colisões no índice), destrói a
textura, o renderizador e a janela, encerra a SDL, libera o buffer e fecha a fonte de quadros.

### 10.7 O player como máquina de estado

A ideia central: **as teclas e o relógio só mudam `posicao` (e outras variáveis), e o passo 4
transforma `posicao` num quadro na tela.** Por isso todas as funções extras ficam simples:

- pausar é parar de somar;
- o reverso é somar negativo;
- a velocidade é multiplicar;
- pular é somar 30;
- voltar ao início é atribuir 0.

O player nunca "lê o vídeo em sequência". Ele sempre pede o quadro que o relógio mandou, e é por isso
que o acesso aleatório da árvore (descer até qualquer chave) é essencial aqui.

### 10.8 Cada funcionalidade, passo a passo

Esta seção segue cada tecla do momento em que é apertada até o quadro aparecer na tela. Todas
seguem o mesmo roteiro:

```
tecla ──▶ switch muda uma variável ──▶ (mesma volta do laço) relógio e limites
      ──▶ alvo = (int)posicao ──▶ se mudou algo: quadros_obter → filtro_aplicar → textura
```

Então, para entender uma funcionalidade, basta responder a três perguntas: **qual variável ela
muda**, **o que os limites fazem com isso** e **de onde `quadros_obter` vai tirar o quadro**
(cache, índice ou árvore).

Lembrete dos custos de `quadros_obter`, que aparecem em todos os casos abaixo:

| Situação do quadro pedido | O que acontece | Leituras de nó | Tempo aproximado |
|---|---|---|---|
| está no cache (um dos 16 mais recentes) | acerto, devolve da memória | 0 | instantâneo |
| já foi visto, mas saiu do cache | índice dá a folha, lê a sequência | ~239 | ~16 ms |
| nunca foi visto | desce a árvore, guarda no índice, lê a sequência | ~243 | ~16 ms |

#### Pausar e continuar (Espaço)

```c
case SDLK_SPACE: pausado = !pausado; break;
```

- **Ao pausar:** o relógio continua medindo o `dt`, mas a linha `if (!pausado) posicao += …` não soma nada. Então `posicao` fica parada, `alvo` continua igual a `exibido`, e a condição `alvo != exibido` é falsa. Resultado: **nenhum quadro é lido nem processado**, e a textura já carregada continua sendo desenhada. O `SDL_Delay(10)` no fim do laço evita que ele gire à toa e ocupe a CPU.
- **Ao continuar:** o detalhe importante é que `t_ant = t` é atualizado **em toda volta**, inclusive em pausa. Por isso, ao despausar, o próximo `dt` é só o tempo de uma volta, e não o tempo total em que o vídeo ficou parado. Se `t_ant` só fosse atualizado tocando, o vídeo daria um salto ao despausar.
- No título aparece `| PAUSA` e o fps vai a 0.

#### Avançar um quadro (→ em pausa)

```c
case SDLK_RIGHT: posicao += pausado ? 1 : VIDEO_FPS; break;
```

1. `posicao` aumenta 1. Se era 150,7, vira 151,7.
2. `alvo = 151`, diferente de `exibido = 150`, então `quadros_obter(151)` é chamado.
3. Na maioria das vezes, o 151 **não está no cache** (o vídeo estava parado no 150). Se ele já tinha passado antes, o índice dá a folha sem descer a árvore. Caso contrário, a árvore é descida e o contador "buscas na árvore" sobe 1.
4. As ~239 folhas do quadro são lidas, o filtro é aplicado e a textura é atualizada.

Custo: uma leitura de quadro, cerca de 16 ms. Imperceptível ao apertar a tecla.

#### Voltar um quadro (← em pausa)

1. `posicao` diminui 1 e `alvo = 149`.
2. Aqui o **cache faz diferença**: se você chegou ao 150 avançando, o 149 foi mostrado logo antes e ainda está entre os 16 mais recentes. Então `quadros_obter(149)` é um **acerto**: zero leituras de disco, só `lru_para_frente` para marcá-lo como recente.
3. Dá para voltar até uns 15 quadros assim, sem tocar no disco. Depois disso, os quadros já saíram do cache e são lidos de novo, mas pelo índice, sem descer a árvore.

Repare na diferença: a **árvore** só sabe andar para a frente pelas folhas (`proxima`), mas o player
volta sem problema, porque cada quadro é pedido pelo número, e não "o anterior ao atual".

#### Pular 1 segundo (→ e ← tocando)

Com o vídeo tocando, as setas somam ou subtraem `VIDEO_FPS` (30), ou seja, 1 s.

- **→ (+30):** o quadro de destino normalmente nunca foi visto, então é uma descida na árvore. Depois disso a reprodução continua normalmente a partir dele.
- **← (−30):** o cache tem só os 16 últimos quadros (cerca de meio segundo a 1×), então 30 quadros atrás já saíram dele. Mas o quadro **já foi visto**, então o índice dá a folha na hora, **sem descer a árvore**. Os quadros seguintes também estão no índice, porque acabaram de passar.
- **Perto das pontas:** se o vídeo estiver no 290 e você apertar →, `posicao` vira 320. Os limites (próxima seção) fazem o resto: com loop ligado, volta para o 0. Sem loop, para no 299 e pausa.

#### Ir ao início e ao fim (Home / End)

```c
case SDLK_HOME: posicao = 0; break;
case SDLK_END:  posicao = q.nquadros - 1; break;
```

Atribuição direta, sem conta. O quadro 0 provavelmente está no índice (foi o primeiro mostrado), e o
299 só estará se o vídeo já tiver chegado ao fim alguma vez. É o caso que mais mostra a vantagem do
acesso aleatório: chegar ao 299 seguindo `proxima` desde a folha 0 exigiria ler cerca de 71 mil
folhas, enquanto descendo a árvore são 4 nós.

Se o vídeo estiver tocando com loop, o End leva ao 299, e na volta seguinte do laço a posição passa
de 300 e recomeça do 0. Por isso, tocando, o End parece "reiniciar" o vídeo.

#### Os limites (o que acontece nas pontas)

```c
if (posicao >= q.nquadros) {
    if (loop && !pausado) posicao = 0;
    else { posicao = q.nquadros - 1; if (!pausado) pausado = 1; }
} else if (posicao < 0) {
    if (loop && !pausado) posicao = q.nquadros - 1;
    else { posicao = 0; if (!pausado) pausado = 1; }
}
```

| Situação | Loop ligado | Loop desligado |
|---|---|---|
| tocando para a frente e passou do 299 | volta ao 0 | fica no 299 e pausa |
| tocando ao contrário e passou do 0 | vai ao 299 | fica no 0 e pausa |
| em pausa, → no 299 ou ← no 0 | fica onde está | fica onde está |

Em pausa, o loop é ignorado de propósito: apertar → no último quadro não deve pular para o primeiro.

#### Reprodução reversa (R)

```c
case SDLK_r: reverso = !reverso; break;
...
posicao += (reverso ? -1 : 1) * dt * VIDEO_FPS * VELOCIDADES[vel];
```

Só troca o sinal da soma. Com o vídeo tocando, `posicao` passa a diminuir no mesmo ritmo, e os
quadros são pedidos em ordem decrescente: 150, 149, 148…

- **Logo após apertar R**, os primeiros cerca de 15 quadros vêm do **cache**, porque são justamente os últimos mostrados.
- **Depois disso**, cada quadro é lido de novo, mas pelo **índice**, porque todos já passaram pela tela.
- **Custo:** igual ao da reprodução normal. A árvore não tem ponteiro para a folha anterior, mas isso não importa, porque cada quadro é localizado pelo número dele (índice ou descida). Dentro do quadro, a leitura continua sendo para a frente pelo `proxima`, e só a ordem dos quadros é invertida.
- Ao chegar ao 0 com loop, vai para o 299 e continua voltando.
- O R também vale em pausa: não muda nada na hora, mas ao despausar o vídeo já anda para trás. As setas, por outro lado, não dependem do R: → sempre avança e ← sempre volta.

#### Mudar a velocidade (+ e −)

```c
case SDLK_PLUS: … if (vel < NVEL - 1) vel++; break;
case SDLK_MINUS: … if (vel > 0) vel--; break;
```

`vel` é o índice em `{0.25, 0.5, 1, 1.5, 2, 4}`, e a velocidade multiplica a soma do relógio. Os
testes `vel < NVEL - 1` e `vel > 0` impedem que o índice saia da tabela.

- **Mais lento (0,25× e 0,5×):** `posicao` avança menos de um quadro por quadro de tempo. A 0,25×, ela anda 7,5 quadros por segundo, então `alvo` muda só 7,5 vezes por segundo. Nas voltas em que não muda, nada é lido, e o mesmo quadro continua na tela. Não há interpolação, cada quadro só fica mais tempo visível.
- **Mais rápido (2× e 4×):** a 2×, o player precisaria mostrar 60 quadros por segundo, e a 4×, 120. Cada quadro novo custa cerca de 16 ms de leitura, além do filtro e do envio para a textura, então o player não consegue mostrar todos. Mas como a posição segue o tempo real, ele **pula quadros**: entre duas voltas do laço a posição avança 2, 3 ou mais quadros, e só o último é lido. O vídeo dura certo (5 s a 2×, 2,5 s a 4×), e o "fps" no título mostra quantos quadros por segundo ele realmente conseguiu exibir.
- No título, a velocidade aparece como `0.25x`, `2x` etc.

#### Mudar o filtro (0 a 5)

```c
default:
    if (k >= SDLK_0 && k < SDLK_0 + FILTRO_TOTAL)
        filtro = (Filtro)(k - SDLK_0);
```

As teclas `SDLK_0` a `SDLK_5` têm códigos seguidos, então `k - SDLK_0` dá 0 a 5, que é exatamente
a ordem do `enum Filtro`.

1. `filtro` muda, mas `filtro_exibido` ainda guarda o anterior.
2. A condição `alvo != exibido || filtro != filtro_exibido` fica verdadeira por causa da segunda parte, **mesmo em pausa**.
3. `quadros_obter(alvo)` devolve o **mesmo quadro**, que está na cabeça do cache: **acerto, zero leituras de disco**.
4. `filtro_aplicar` escreve a versão filtrada no buffer `filtrado`, e ela vai para a textura.
5. `filtro_exibido = filtro`, então na volta seguinte nada é refeito.

O custo é só o processamento do filtro na CPU, alguns milissegundos para os 12,4 MB. Como o
filtro **nunca altera o quadro do cache**, apertar 0 devolve a imagem original perfeitamente, sem
precisar relê-la. Se o filtro escrevesse em cima do quadro original, aplicar cinza e depois voltar
ao normal seria impossível sem ler o quadro de novo da árvore.

Com o vídeo tocando, o filtro escolhido é aplicado a cada quadro novo, antes de ir para a textura.

#### Salvar o quadro (S)

```c
snprintf(nome, sizeof nome, "quadro_%04d.ppm", exibido);
exportar_ppm(filtrado, nome);
```

- Salva o buffer `filtrado`, ou seja, **exatamente o que está na tela**, com o filtro.
- O nome usa o número do quadro com 4 dígitos (`quadro_0150.ppm`), na pasta onde o player foi executado.
- O arquivo tem cerca de 24,9 MB: 3840 × 2160 pixels × 3 bytes (RGB).
- A conversão leva um instante e, enquanto isso, o laço fica parado. Se o vídeo estiver tocando, o `dt` da volta seguinte inclui esse tempo, então o vídeo dá um pequeno salto para compensar, em vez de atrasar.

#### Repetição (L)

`loop = !loop`. Não tem efeito imediato. Ela só muda o que os limites fazem quando o vídeo chega a
uma das pontas (veja a tabela acima). No título aparece `| sem loop` quando está desligada.

#### Tela cheia (F)

```c
SDL_SetWindowFullscreen(janela, tela_cheia ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
```

Não lê nada. A textura continua a mesma, e a SDL só desenha maior. O `FULLSCREEN_DESKTOP` usa a
resolução atual do monitor, sem trocar o modo de vídeo, o que é mais rápido e seguro. Como foi
chamado `SDL_RenderSetLogicalSize(3840, 2160)` no início, a proporção 16:9 é mantida com faixas
pretas se o monitor tiver outra proporção.

#### Sair (Q, Esc ou fechar a janela)

`rodando = 0`. O laço termina no fim da volta atual, as estatísticas são impressas no terminal e
tudo é liberado (seção 10.6).

#### Resumo das funcionalidades

| Tecla | Variável alterada | Lê quadro? | De onde vem o quadro, normalmente |
|---|---|---|---|
| Espaço | `pausado` | não | — |
| → em pausa | `posicao += 1` | sim | índice ou árvore |
| ← em pausa | `posicao -= 1` | sim | **cache** |
| → tocando | `posicao += 30` | sim | árvore (quadro novo) |
| ← tocando | `posicao -= 30` | sim | **índice** (quadro já visto) |
| Home / End | `posicao = 0 / 299` | sim | índice / árvore |
| R | `reverso` | a cada quadro | cache no início, depois índice |
| + / − | `vel` | a cada quadro | igual à reprodução normal, pulando quadros se for rápido |
| 0 a 5 | `filtro` | sim, o mesmo quadro | **cache**, sempre |
| S | nenhuma (grava arquivo) | não | usa o buffer `filtrado` |
| L | `loop` | não | — |
| F | `tela_cheia` | não | — |
| Q / Esc | `rodando` | não | — |

#### Aumentando o cache

O terceiro argumento do player muda o número de slots do cache, e com ele o quanto dá para voltar
"de graça":

```
./player arquivo.dat raizABM.dat 64     # ~800 MB, guarda ~2 s de vídeo
```

Com 64 slots, o ← em pausa, o ← tocando (−30 quadros) e o começo do reverso passam a ser acertos. O
limite é a memória do computador: os 300 quadros inteiros ocupariam 3,7 GB.

---

## 11. Funções da SDL usadas

| Função | Para que serve |
|---|---|
| `SDL_Init(SDL_INIT_VIDEO \| SDL_INIT_TIMER)` | liga os subsistemas de vídeo e de tempo |
| `SDL_CreateWindow` | cria a janela (título, posição, tamanho, redimensionável) |
| `SDL_CreateRenderer` | cria o desenhista da janela, com aceleração da placa de vídeo |
| `SDL_CreateTexture(..., SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, 3840, 2160)` | cria a imagem na placa de vídeo, em yuv420p, preparada para ser atualizada a cada quadro |
| `SDL_RenderSetLogicalSize` | faz o desenho usar coordenadas de 3840×2160 e manter a proporção |
| `SDL_GetPerformanceFrequency` / `SDL_GetPerformanceCounter` | relógio de alta precisão (tiques por segundo e tiques atuais) |
| `SDL_PollEvent` | entrega o próximo evento pendente (tecla, fechar janela), sem esperar |
| `SDL_UpdateYUVTexture` | envia os planos Y, U e V para a textura |
| `SDL_RenderClear`, `SDL_RenderCopy`, `SDL_RenderPresent` | limpa, desenha a textura e mostra o resultado na tela |
| `SDL_SetWindowTitle` | escreve o painel no título |
| `SDL_SetWindowFullscreen` | liga e desliga a tela cheia |
| `SDL_Delay` | espera alguns milissegundos |
| `SDL_GetError` | mensagem do último erro da SDL |
| `SDL_DestroyTexture`, `SDL_DestroyRenderer`, `SDL_DestroyWindow`, `SDL_Quit` | liberam tudo no final |

---

## 12. `Makefile`: como tudo é compilado

```make
recuperar: src/recuperar.c + src/bmais.c + src/pilha.c
player:    src/player.c + src/quadros.c + src/hash.c + src/filtros.c
           + src/bmais.c + src/pilha.c + SDL2 + libm
```

- **`recuperar`** não precisa da SDL nem do hash, então compila até numa máquina sem SDL instalada.
- **`player`** junta todos os módulos. As opções da SDL vêm de `sdl2-config --cflags --libs`, e o `-lm` traz a biblioteca matemática por causa do `fmod`.
- Opções: `-O2` (otimização), `-Wall -Wextra` (todos os avisos), `-std=c11` e `-D_POSIX_C_SOURCE=200809L`, que libera o `clock_gettime`.

Comandos:

```
make            # compila os dois
make recuperar  # só o recuperar
make clean      # apaga os executáveis
```

---

## 13. Fluxos completos, do teclado ao disco

### 13.1 Primeira vez que o player mostra o quadro 150

```
relógio: posicao chegou a 150.3 → alvo = 150
 └─ quadros_obter(150)
     ├─ hash_buscar(mapa_cache, 150) ............ não está (falta)
     ├─ localizar_quadro(150)
     │   ├─ hash_buscar(indice, 150) ............ não está
     │   └─ bmais_localizar(1.822.500)
     │       └─ ler_no × 4 (raiz → nível 1 → nível 2 → folha) ... 4 leituras de disco
     │       guarda (folha, pos) no índice
     ├─ pega o slot da cauda e tira o quadro antigo do mapa
     ├─ bmais_ler_sequencia(folha, pos, 12150)
     │   └─ ler_no × ~239 seguindo proxima ................... ~239 leituras de disco
     └─ registra 150 no mapa e move o slot para a cabeça
 ├─ filtro_aplicar → buffer filtrado
 └─ SDL_UpdateYUVTexture → tela
```

### 13.2 O mesmo quadro de novo, logo depois (por exemplo, trocando o filtro em pausa)

```
quadros_obter(150)
 └─ hash_buscar(mapa_cache, 150) ... está (acerto) → lru_para_frente → 0 leituras de disco
```

### 13.3 O quadro 150 na segunda volta do loop (já saiu do cache)

```
quadros_obter(150)
 ├─ hash_buscar(mapa_cache, 150) ... não está
 ├─ localizar_quadro(150)
 │   └─ hash_buscar(indice, 150) ... está → (folha, pos) sem descer a árvore
 └─ bmais_ler_sequencia ............ ~239 leituras de disco
```

### 13.4 `recuperar --rapido`, um quadro

```
bmais_localizar(f × 12150) ....... 4 leituras (descida)
bmais_ler_sequencia(12150) ....... ~239 leituras (folhas pelo proxima)
fwrite de 12.441.600 bytes
```

### 13.5 `recuperar` normal, um quadro

```
12.150 × bmais_buscar ............ 12.150 × 4 = 48.600 leituras de nó
12.150 × fwrite de 1.024 bytes
```

### Resumo dos custos

| Operação | Leituras de nó |
|---|---|
| `bmais_buscar` (1 chave, 1 KB) | 4 |
| Quadro pelo modo normal | 48.600 |
| Quadro com descida + sequência | ~243 |
| Quadro com índice + sequência | ~239 |
| Quadro que está no cache | 0 |
