# Adaptador Linux

Esta camada será responsável somente por:

1. Criar a janela nativa no Linux/Crostini.
2. Receber frames ARGB32 produzidos pelo renderer NML.
3. Apresentar os pixels na janela.
4. Capturar teclado, mouse, foco e redimensionamento.
5. Encaminhar eventos normalizados ao ciclo reativo NML.

O contrato de frame deve transportar largura, altura, stride, formato de pixel e buffer ARGB32. O contrato de entrada deve mapear eventos de janela para os tipos de evento já usados pela NML.

## Bloqueio de integração identificado

O runtime Nebula atualmente expõe `graphics_present`, `graphics_info` e `graphics_input_poll` por uma implementação de backend voltada à ABI gráfica do ZenithOS. O runtime integrado NML expõe a superfície e o frame, mas não há ainda uma API pública de host para entregar essa superfície a uma janela Linux.

A implementação do adaptador não deve inventar uma segunda renderização. A próxima alteração técnica é definir uma ponte C/ABI explícita entre o executável gerado pelo Nebula e o adaptador SDL2, mantendo NML como dona do buffer e do ciclo de renderização.
