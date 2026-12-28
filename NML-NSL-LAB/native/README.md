# Adaptador Linux SDL2

O adaptador é implementado no backend C opcional emitido pelo compilador Nebula. Ele é ativado somente ao compilar a aplicação com `-DNEBULA_ENABLE_LINUX_GRAPHICS`; sem essa macro, o caminho de framebuffer ZenithOS e o comportamento de outros binários permanecem inalterados.

## Contrato

- `graphics_present`: recebe dimensões, stride, formato e a lista ARGB32 da superfície NML; converte os pixels para ARGB8888 e apresenta a textura numa janela SDL2.
- `graphics_info`: retorna dimensões atuais da janela Linux.
- `graphics_input_poll`: normaliza fechamento, redimensionamento, foco, movimento/pressionamento/liberação do mouse e teclado no vetor de oito campos já usado pelo ABI gráfico.
- `graphics_yield`: cede tempo ao event loop por meio de SDL.

A superfície, layout, hit testing, reatividade e rasterização continuam sob responsabilidade da NML. SDL2 não desenha componentes, não interpreta Style-IR e não calcula geometria.

## Eventos normalizados

| Tipo | Evento |
|---:|---|
| 1 | Mouse pressionado |
| 2 | Mouse liberado |
| 3 | Tecla pressionada |
| 4 | Foco recebido |
| 5 | Foco perdido |
| 6 | Tecla liberada |
| 7 | Movimento do ponteiro |
| 8 | Fechamento da janela |
| 9 | Redimensionamento |

Os eventos de ponteiro são convertidos para as coordenadas da superfície NML. O host executa hit testing e encaminha os eventos válidos ao runtime reativo.

## Compilação

`scripts/build.sh` recompila o compilador Nebula com o bootstrap Stage2, gera o C da aplicação e o liga com `sdl2-config`. O executável resultante depende da biblioteca SDL2 do sistema.


## Motores nativos da NSL no laboratório

O build completo do laboratório não usa `cli_engine_stubs.inc`. Ele compila a biblioteca Taffy em Rust e liga `native/graphics_bridge.cpp` da NSL com HarfBuzz, Skia CPU/GPU, EGL/OpenGL e SDL2. A suíte `NSL/native/build-and-test.sh` é executada antes da ligação final e valida o pipeline nativo e a ABI consumida por Nebula.

A biblioteca dinâmica `libnsl_native_taffy.so` é copiada para `NML-NSL-LAB/build/`; o executável usa RPATH relativo (`$ORIGIN`) para encontrá-la. As demais bibliotecas gráficas são dependências do sistema Linux e devem estar instaladas no Crostini.
