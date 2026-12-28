# NML + NSL Advanced Laboratory

Aplicativo de laboratório para validar o ecossistema Nebula + NML + NSL em Linux x86_64 (ChromeOS/Crostini).

## Objetivo

O laboratório fica isolado na raiz do repositório ZenithOS. Ele não faz parte do kernel nem altera o boot do sistema operacional.

- Nebula: orquestração, cenários, estado do laboratório e testes.
- NML: documentos, árvore visual, layout, Signals, eventos e rasterização ARGB32.
- NSL: temas, estados visuais e geração Style-IR v2.
- Adaptador Linux: janela nativa, apresentação dos pixels e captura de teclado/mouse.

## Estado e limite técnico atual

O caminho de runtime integrado já existe nos repositórios: `nml_integrated_frame` atualiza reatividade, calcula layout com Style-IR v2 e renderiza a superfície NML. `nsl_runtime_emitir_style_ir_v2` recompila os estilos para tema, viewport e estados ativos.

O runtime integrado atual ainda não fornece uma API pública de janela Linux. A apresentação NML existente por `graphics_present` é uma ABI de framebuffer ZenithOS. Por isso, a janela Linux precisa de um adaptador nativo de plataforma. O núcleo do laboratório e os cenários continuam em Nebula; o adaptador não reimplementará NML, NSL, layout ou lógica de interface.

Não declarar o laboratório como aplicação gráfica concluída até a ponte de apresentação e entrada Linux estar implementada e testada.

## Estrutura

- `nebula.project`: manifesto do build integrado.
- `src/main.nbx`: ponto de entrada Nebula.
- `ui/laboratory.nml`: interface de teste NML.
- `styles/laboratory.nsl`: tema e estados NSL.
- `scripts/build.sh`: build para Linux x86_64.
- `native/`: adaptadores específicos do Linux.

## Requisitos

- Linux x86_64 (ChromeOS Linux/Crostini).
- Compilador Nebula instalado.
- Repositórios Nebula, Nebula-Markup-Language e Nebula-Stylish-Language disponíveis localmente.
- Compilador C11 para os adaptadores nativos.
- SDL2 de desenvolvimento será necessário para a janela Linux.

## Build

Ajuste os caminhos por variáveis de ambiente, se os repositórios não estiverem nos diretórios padrão:

```sh
export NEBULA_REPO="$HOME/Nebula"
export NML_REPO="$HOME/Nebula-Markup-Language"
export NSL_REPO="$HOME/Nebula-Stylish-Language"
bash NML-NSL-LAB/scripts/build.sh
```

O build integrado inicial valida e compila as três linguagens e produz a aplicação Nebula integrada. A etapa de janela Linux é separada e só será habilitada quando a ponte C/ABI de apresentação e entrada estiver conectada ao executável Nebula.

## Execução

```sh
./NML-NSL-LAB/build/nebula_app
```

## Alvo

Executável ELF64 para Linux x86_64, compatível com o ambiente Linux do ChromeOS em máquinas x86_64. Não é APK, página web, imagem de disco ou binário freestanding do ZenithOS.
