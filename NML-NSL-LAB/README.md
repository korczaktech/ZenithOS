# NML + NSL Advanced Laboratory

Aplicativo gráfico nativo para testar o ecossistema Nebula + NML + NSL no Linux x86_64 do ChromeOS (Crostini). O projeto fica isolado na raiz de ZenithOS e não altera o kernel nem o boot do sistema.

## Responsabilidades

- **Nebula:** inicialização, orquestração, estado do laboratório, event loop e cenários de teste.
- **NML:** árvore de interface, identidade dos elementos, layout, Signals, handlers, hit testing, rasterização ARGB32 e recursos.
- **NSL:** cascata visual, estados normal/sobreposto/pressionado e geração de Style-IR v2 para vários elementos. O laboratório também compila e executa a suíte nativa separada de Taffy (layout), HarfBuzz (shaping) e Skia (rasterização CPU/GPU).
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

No ChromeOS, habilite o ambiente Linux e instale as dependências:

```sh
sudo apt update
sudo apt install -y build-essential cargo rustc libsdl2-dev pkg-config libharfbuzz-dev libfontconfig1-dev libskia-dev libegl-dev libgl-dev fonts-dejavu-core
```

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

Para diretórios diferentes:

```sh
NEBULA_REPO="$HOME/Nebula" \
NML_REPO="$HOME/Nebula-Markup-Language" \
NSL_REPO="$HOME/Nebula-Stylish-Language" \
bash NML-NSL-LAB/scripts/build.sh
```

O script recompila o compilador Nebula a partir do Stage2, compila as CLIs NML/NSL, executa o orquestrador de integração, compila e valida os motores nativos Taffy/HarfBuzz/Skia e liga o executável Linux com SDL2 e a ponte C++ real da NSL. O manifesto mantém um binding estático de referência para o build; em runtime, a aplicação gera o lote completo de estilos para todos os elementos e o autoteste valida esse caminho. Durante o build, também prepara na pasta de módulos do aplicativo os módulos padrão `sistema` e `runtime_texto` a partir da biblioteca padrão atual do Nebula, além do adaptador `zenith_graphics` do NML; essas cópias são ignoradas pelo Git.

Artefato final:

```
NML-NSL-LAB/build/nebula_app
NML-NSL-LAB/build/libnsl_native_taffy.so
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

O build executa primeiro os testes nativos reais Taffy/HarfBuzz/Skia, incluindo o pipeline Style-IR v2 → Taffy → HarfBuzz → Skia CPU/GPU. O autoteste do aplicativo verifica análise e IR NML, runtime, múltiplos bindings NSL, Style-IR v2, primeiro frame, evento e Signal, diferença real de pixels, estado pressionado, layout e preservação/liberação de recursos.

## Integração contínua e distribuição

O projeto usa dois workflows independentes:

- **NML + NSL Laboratory — Validation** (`.github/workflows/nml-nsl-lab.yml`): executa em alterações do laboratório e dos próprios workflows. Compila o programa no runner apenas para executar os testes de integração, verifica o ELF e testa instalação/remoção do atalho. Não envia artefatos.
- **NML + NSL Laboratory — Linux Distribution** (`.github/workflows/nml-nsl-lab-artifact.yml`): não roda a cada push. É iniciado manualmente em Actions ou por uma tag `nml-nsl-lab-v*`. Gera o pacote `NML-NSL-LAB-linux-x86_64.tar.gz` e publica um artifact com retenção de 14 dias.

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

O pacote mantém a estrutura de diretórios necessária ao runtime: executável e biblioteca Taffy em `build/`, documentos NML/NSL em `ui/` e `styles/`, e launchers em `scripts/`.

## Plataforma e distribuição

O alvo é ELF64 Linux x86_64. O binário usa SDL2, Skia, HarfBuzz, FontConfig, EGL e OpenGL do sistema, além da biblioteca Taffy distribuída ao lado do executável. É destinado ao ambiente Linux do ChromeOS em máquinas x86_64, não ao Android nem ao ChromeOS nativo sem o contêiner Linux. Instale as dependências de runtime correspondentes no Crostini antes de executar. O laboratório não é um executável freestanding do ZenithOS.

## Limites explícitos

O renderer continua sendo o renderer CPU da NML. A janela SDL2 apenas apresenta seus pixels. O pipeline atual não declara aceleração GPU do NML, tipografia avançada além do backend já efetivamente utilizado, nem suporte a Windows/macOS. O texto do renderer NML permanece sujeito às limitações da implementação bitmap atual.
