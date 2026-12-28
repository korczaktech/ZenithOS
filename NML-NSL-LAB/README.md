# NML + NSL Advanced Laboratory

Aplicativo gráfico nativo para testar o ecossistema Nebula + NML + NSL no Linux x86_64 do ChromeOS (Crostini). O projeto fica isolado na raiz de ZenithOS e não altera o kernel nem o boot do sistema.

## Responsabilidades

- **Nebula:** inicialização, orquestração, estado do laboratório, event loop e cenários de teste.
- **NML:** árvore de interface, identidade dos elementos, layout, Signals, handlers, hit testing, rasterização ARGB32 e recursos.
- **NSL:** cascata visual, estados normal/sobreposto/pressionado e geração de Style-IR v2 para vários elementos.
- **SDL2:** adaptador de plataforma Linux para janela, apresentação do buffer NML, teclado, mouse, foco e redimensionamento. Não implementa layout nem renderização de interface.

## Contrato de estilo

As regras NSL usam referências explícitas no formato `regra(botao, @id_do_elemento)`. O estado de hover é denominado `sobreposto` na gramática NSL; os eventos do laboratório convertem a movimentação do ponteiro para esse estado.

## Requisitos

No ChromeOS, habilite o ambiente Linux e instale as dependências:

```sh
sudo apt update
sudo apt install -y build-essential libsdl2-dev pkg-config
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

O script recompila o compilador Nebula a partir do Stage2 para incorporar o backend SDL2 opcional, compila as CLIs NML/NSL, executa o orquestrador de integração e gera o executável Linux. O manifesto mantém um binding estático de referência para o build; em runtime, a aplicação gera o lote completo de estilos para todos os elementos e o autoteste valida esse caminho. Durante o build, também prepara na pasta de módulos do aplicativo os módulos padrão `sistema` e `runtime_texto` a partir da biblioteca padrão atual do Nebula, além do adaptador `zenith_graphics` do NML; essas cópias são ignoradas pelo Git.

Artefato final:

```
NML-NSL-LAB/build/nebula_app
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

O teste verifica análise e IR NML, runtime, múltiplos bindings NSL, Style-IR v2, primeiro frame, evento e Signal, diferença real de pixels, estado pressionado, layout e preservação/liberação de recursos.

## Integração contínua e distribuição

O projeto usa dois workflows independentes:

- **NML + NSL Laboratory — Validation** (`.github/workflows/nml-nsl-lab.yml`): executa em alterações do laboratório e dos próprios workflows. Compila o programa no runner apenas para executar os testes de integração, verifica o ELF e testa instalação/remoção do atalho. Não envia artefatos.
- **NML + NSL Laboratory — Linux Distribution** (`.github/workflows/nml-nsl-lab-artifact.yml`): não roda a cada push. É iniciado manualmente em Actions ou por uma tag `nml-nsl-lab-v*`. Gera o pacote `NML-NSL-LAB-linux-x86_64.tar.gz` e publica um artifact com retenção de 14 dias.

Para gerar uma distribuição quando o laboratório estiver pronto, abra **Actions → NML + NSL Laboratory — Linux Distribution → Run workflow**. A validação normal não gera pacote nem faz upload.

## Plataforma e distribuição

O alvo é ELF64 Linux x86_64. O binário usa SDL2 dinâmica e é destinado ao ambiente Linux do ChromeOS em máquinas x86_64, não ao Android nem ao ChromeOS nativo sem o contêiner Linux. O laboratório não é um executável freestanding do ZenithOS.

## Limites explícitos

O renderer continua sendo o renderer CPU da NML. A janela SDL2 apenas apresenta seus pixels. O pipeline atual não declara aceleração GPU do NML, tipografia avançada além do backend já efetivamente utilizado, nem suporte a Windows/macOS. O texto do renderer NML permanece sujeito às limitações da implementação bitmap atual.
