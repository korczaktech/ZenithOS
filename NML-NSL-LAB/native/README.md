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
