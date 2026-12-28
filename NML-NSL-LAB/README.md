# NML + NSL Advanced Laboratory

Aplicativo gráfico nativo para testar o ecossistema Nebula + NML + NSL no Linux x86_64 do ChromeOS (Crostini). O projeto fica isolado na raiz de ZenithOS e não altera o kernel nem o boot do sistema.

## Responsabilidades

- **Nebula:** inicialização, orquestração, estado do laboratório, event loop e cenários de teste.
- **NML:** árvore de interface, identidade dos elementos, layout, Signals, handlers, hit testing, rasterização ARGB32 e recursos.
- **NSL:** cascata visual, estados normal/sobreposto/pressionado e geração de Style-IR v2 para vários elementos. No modo full, o laboratório também compila e executa os motores nativos Taffy, HarfBuzz e Skia CPU/GPU. O modo core mantém o runtime real NML/NSL sem exigir o pacote Skia do sistema.
- **SDL2:** adaptador de plataforma Linux para janela, apresentação do buffer NML, teclado, mouse, foco e redimensionamento. Não implementa layout nem renderização de interface.

## Contrato de estilo

As regras NSL usam referências explícitas no formato `regra(botao, @id_do_elemento)`. O estado de hover é denominado `sobreposto` na gramática NSL; os eventos do laboratório convertem a movimentação do ponteiro para esse estado.

## Versões de integração

Os workflows de validação e distribuição fixam os três repositórios nas revisões que passaram juntas na integração:

- Nebula: `e676ea6636d04aa82a27fd6d8e09e0178478986e`
- NML: `dc41aabb260895badb132f8fe93d8195ad70f7e5`
- NSL: `a386cfa6efce7dd3b3bebf4b4ce4f3ba22f5af02`

As revisões são atualizadas em conjunto somente depois de uma nova execução integrada bem-sucedida. Isso evita que um push independente em Nebula, NML ou NSL altere silenciosamente a toolchain usada pelo Laboratório.

## Requisitos

No ChromeOS, habilite o ambiente Linux e instale as dependências do modo core:

```sh
sudo apt update
sudo apt install -y build-essential libsdl2-dev fonts-dejavu-core python3 git file binutils
```

O modo core é selecionado automaticamente quando o sistema não oferece Skia de desenvolvimento. Ele executa o runtime real de Nebula, NML e NSL Style-IR v2, usando o renderer NML e a janela SDL2. As APIs nativas Skia não são habilitadas nesse modo.

O modo full acrescenta a compilação e os testes separados dos motores nativos Taffy, HarfBuzz e Skia CPU/GPU. Para esse modo, o sistema precisa de Cargo/Rust, C++, `pkg-config`, HarfBuzz, FontConfig, EGL, OpenGL e headers/bibliotecas Skia. Em Debian estável/Crostini, `libskia-dev` não consta no catálogo estável consultado; por isso ele não é requisito do modo core.

Os repositórios devem estar nestes diretórios (ou ser configurados por variáveis):

- `~/Nebula`
- `~/Nebula-Markup-Language`
- `~/Nebula-Stylish-Language`

Inicialize o submódulo exigido pelo NSL antes do build:

```sh
git -C "$HOME/Nebula-Stylish-Language" submodule update --init --recursive
```

O repositório Nebula precisa conter o bootstrap self-hosted `build/nebula-stage2`.

## Regressões cobertas

A compilação integrada também exercita tipos públicos importados entre módulos NML/NSL. O backend C do Nebula resolve e armazena em cache o nome canônico da declaração de origem em parâmetros, variáveis, listas, literais de estruturas e variantes de enumeração, evitando referências C ao alias do módulo consumidor e preservando a prioridade e os literais de ABI dos tipos internos `NebulaResultado` e `NebulaOpcional`.

## Build

Na raiz do repositório ZenithOS:

```sh
bash NML-NSL-LAB/scripts/build.sh
```

Para executar explicitamente o modo full quando todas as dependências nativas estiverem instaladas:

```sh
LAB_NATIVE_ENGINES=full bash NML-NSL-LAB/scripts/build.sh
```

Para forçar o modo core:

```sh
LAB_NATIVE_ENGINES=core bash NML-NSL-LAB/scripts/build.sh
```

Para diretórios diferentes:

```sh
NEBULA_REPO="$HOME/Nebula" \
NML_REPO="$HOME/Nebula-Markup-Language" \
NSL_REPO="$HOME/Nebula-Stylish-Language" \
bash NML-NSL-LAB/scripts/build.sh
```

O script recompila o compilador Nebula a partir do Stage2, compila as CLIs NML/NSL e executa o orquestrador de integração. Em modo core, liga o runtime integrado e SDL2; em modo full, também compila e testa a suíte Taffy/HarfBuzz/Skia e liga a ponte C++ nativa da NSL. A interface atual usa o layout e o renderer da NML; a NSL fornece a cascata e o Style-IR v2. O manifesto mantém um binding estático de referência para o build; em runtime, a aplicação gera o lote completo de estilos para todos os elementos e o autoteste valida esse caminho. Durante o build, prepara os módulos padrão `sistema` e `runtime_texto` a partir da biblioteca padrão Nebula, além do adaptador `zenith_graphics` do NML; essas cópias são ignoradas pelo Git.

Artefato final:

```
NML-NSL-LAB/build/nebula_app
NML-NSL-LAB/build/libnsl_native_taffy.so (somente no modo full)
```

## Executar

```sh
bash NML-NSL-LAB/scripts/run.sh
```

O launcher define o diretório do projeto para que os arquivos NML e NSL sejam resolvidos corretamente. A janela pode ser redimensionada. O laboratório encaminha eventos de mouse e teclado ao ciclo de reatividade NML, atualiza estados visuais pela NSL e reapresenta os frames.

Para instalar o atalho no launcher de aplicativos Linux do ChromeOS:

```sh
bash NML-NSL-LAB/scripts/install-desktop.sh
```

Para remover o atalho:

```sh
bash NML-NSL-LAB/scripts/uninstall-desktop.sh
```

## Teste automatizado

```sh
bash NML-NSL-LAB/scripts/test.sh
```

No modo full, o build executa primeiro os testes nativos reais Taffy/HarfBuzz/Skia, incluindo o pipeline Style-IR v2 → Taffy → HarfBuzz → Skia CPU/GPU. Em core, o autoteste valida o caminho usado no Crostini: análise e IR NML, runtime, múltiplos bindings NSL, Style-IR v2, primeiro frame, evento e Signal, atualização incremental e completa com paridade exata de pixels, estado pressionado, layout e ciclo de recursos.

## Integração contínua e distribuição

O projeto usa dois workflows independentes:

- **NML + NSL Laboratory — Validation** (`.github/workflows/nml-nsl-lab.yml`): executa em alterações do laboratório e dos próprios workflows. Compila o programa no runner apenas para executar os testes de integração, verifica o ELF e testa instalação/remoção do atalho. Não envia artefatos.
- **NML + NSL Laboratory — Linux Distribution** (`.github/workflows/nml-nsl-lab-artifact.yml`): não roda a cada push. É iniciado manualmente em Actions ou por uma tag `nml-nsl-lab-v*`. Gera o pacote `NML-NSL-LAB-linux-x86_64.tar.gz` em modo core, sem dependência de Skia, e publica um artifact com retenção de 14 dias. O job full separado da validação cobre os motores Taffy/HarfBuzz/Skia.

Para gerar uma distribuição quando o laboratório estiver pronto, abra **Actions → NML + NSL Laboratory — Linux Distribution → Run workflow**. A validação normal não gera pacote nem faz upload.

## Executar o pacote distribuído

Depois de baixar `NML-NSL-LAB-linux-x86_64.tar.gz` em Actions, extraia o pacote:

```sh
tar -xzf NML-NSL-LAB-linux-x86_64.tar.gz
cd NML-NSL-LAB
bash scripts/run.sh
```

Para instalar o atalho do aplicativo no launcher Linux do ChromeOS:

```sh
bash scripts/install-desktop.sh
```

O pacote de distribuição é gerado no modo core para funcionar no Crostini estável: executável em `build/`, documentos NML/NSL em `ui/` e `styles/`, e launchers em `scripts/`. A biblioteca Taffy só acompanha builds locais no modo full.

## Plataforma e distribuição

O alvo é ELF64 Linux x86_64 para o contêiner Crostini. O modo core depende de SDL2; o modo full também usa Skia, HarfBuzz, FontConfig, EGL, OpenGL e a biblioteca Taffy distribuída ao lado do executável. O laboratório não é um executável freestanding do ZenithOS e não altera o kernel nem o boot.

## Limites explícitos

O renderer continua sendo o renderer CPU da NML. A janela SDL2 apenas apresenta seus pixels. O pipeline atual não declara aceleração GPU do NML, tipografia avançada além do backend já efetivamente utilizado, nem suporte a Windows/macOS. O texto do renderer NML permanece sujeito às limitações da implementação bitmap atual.
