# Fase 0 — Fundação e definição do ZenithOS

**Status:** concluída documentalmente  
**Escopo:** identidade, objetivos, limites, decisões técnicas iniciais, organização e critérios de evolução.  
**Não inclui:** implementação do bootloader, kernel, drivers ou qualquer subsistema executável.

## 1. Identidade

- Nome: ZenithOS.
- Responsável: Korczak Technologies.
- Tipo: sistema operacional independente.
- Repositório: `korczaktech/ZenithOS`.
- Branch principal: `main`.
- Diretório de projeto: `1.0/`.
- Versão registrada: `0.0.1`.

O nome do diretório `1.0` representa a organização da base do projeto e não afirma que o sistema já seja uma versão 1.0 pronta para uso.

## 2. Objetivo central

Desenvolver um sistema operacional próprio que inicialize diretamente em uma máquina compatível e controle seus recursos por meio de um kernel, drivers, serviços e interfaces próprios.

O sistema deverá evoluir de uma base mínima inicializável para um ambiente de usuário completo. A prioridade é correção arquitetural, previsibilidade, segurança, eficiência mensurável e capacidade de manutenção.

## 3. Princípios

1. Independência de sistemas operacionais hospedeiros durante a execução instalada.
2. Separação clara entre boot, kernel, plataforma, drivers, serviços e espaço de usuário.
3. C++20 como linguagem principal e Assembly x86_64 somente onde necessário.
4. Interfaces entre subsistemas explícitas, versionadas e documentadas.
5. Código de kernel freestanding, sem pressupor libc ou runtime de um sistema hospedeiro.
6. Segurança por isolamento, validação de parâmetros e privilégio mínimo.
7. Portabilidade por abstrações de plataforma, sem fingir suporte não testado.
8. Testabilidade desde os primeiros componentes.
9. Nenhuma funcionalidade será declarada implementada apenas porque existe uma pasta ou documento.
10. Decisões experimentais devem ser identificadas como tais e substituídas por decisões verificadas quando houver evidência.

## 4. Decisões técnicas fixadas

| Área | Decisão |
|---|---|
| Arquitetura inicial | x86_64 |
| Firmware | UEFI |
| Bootloader | ZBL, aplicação UEFI |
| Formato do executável UEFI | PE32+ |
| Formato do kernel | ELF64 |
| Linguagem principal | C++20 |
| Linguagem de baixo nível | Assembly x86_64 |
| Assembler | NASM |
| Família de compiladores | Clang/LLVM |
| Linker | LLD |
| Build system | CMake |
| Gerador de build | Ninja |
| Emulação | QEMU |
| Depuração | GDB |
| Modelo do kernel | Monolítico modular |
| Repositório | Único, com subsistemas separados sob `1.0/` |

Essas escolhas definem a direção do projeto. Versões exatas, flags, scripts e configuração de compilação cruzada pertencem à Fase 2.

## 5. Escopo inicial

A plataforma inicial será PC x86_64 com UEFI. O primeiro objetivo funcional será carregar o kernel ELF64, transferir o controle de forma documentada e permitir que o kernel inicialize sem depender de um sistema operacional hospedeiro.

O projeto será desenvolvido e testado primeiro em QEMU. A validação em hardware real será progressiva e limitada aos dispositivos efetivamente suportados.

## 6. Fora do escopo inicial

- BIOS legado e boot em modo real.
- ARM64 e outras arquiteturas.
- Compatibilidade binária com Windows, Linux ou macOS.
- Suporte universal a todo hardware.
- Interface gráfica completa antes da base de kernel e drivers.
- Dependência de Linux ou Windows em tempo de execução.
- Promessas de desempenho ou consumo de memória sem benchmarks reproduzíveis.

Esses itens podem ser considerados em fases futuras, mas não bloqueiam a primeira plataforma.

## 7. Componentes oficiais

- **ZBL:** Zenith Boot Loader.
- **ZK:** Zenith Kernel.
- **HAL:** Hardware Abstraction Layer.
- **ZDF:** Zenith Driver Framework.
- **ZenithFS:** sistema de arquivos nativo.
- **VFS:** Virtual File System.
- **ZIPC:** Zenith Interprocess Communication.
- **ZSF:** Zenith Security Framework.
- **Zeus:** terminal do sistema.

Os nomes identificam responsabilidades arquiteturais. Não indicam que os componentes já estejam implementados.

## 8. Estrutura de repositório

A árvore atual em `1.0/` é uma estrutura de destino organizada por subsistema. Diretórios vazios com `.gitkeep` são apenas pontos de organização.

A documentação oficial de responsabilidade dos diretórios está na seção de estrutura de [ARCHITECTURE.md](architecture/ARCHITECTURE.md).

Documentos antigos relacionados à linguagem Nebula permanecem como material histórico até uma decisão específica de arquivamento ou remoção. Eles não definem a linguagem de implementação atual do ZenithOS.

## 9. Convenções de engenharia

- Código C++: padrão C++20, compilação freestanding nos componentes de kernel.
- Assembly: sintaxe NASM para x86_64.
- Cabeçalhos e interfaces públicas devem documentar pré-condições, pós-condições, ownership e regras de concorrência quando aplicável.
- Tipos e tamanhos usados em interfaces de hardware devem ter largura explícita.
- Endereços físicos, endereços virtuais e ponteiros não devem ser tratados como conceitos intercambiáveis.
- Operações privilegiadas devem ficar encapsuladas em interfaces de arquitetura.
- Nenhuma alocação dinâmica, exceção, RTTI ou biblioteca padrão será presumida disponível no kernel; cada recurso deverá ser habilitado deliberadamente.
- Logs e erros devem ser diagnosticáveis sem depender da interface gráfica.
- Commits devem ser pequenos e descrever a mudança realizada.

## 10. Critérios para encerrar a Fase 0

- [x] Nome, propósito e escopo definidos.
- [x] Plataforma inicial escolhida.
- [x] Linguagens e modelo de kernel definidos.
- [x] Formatos de boot e kernel definidos.
- [x] Ferramentas de desenvolvimento de referência escolhidas.
- [x] Subsistemas oficiais identificados.
- [x] Estrutura de diretórios documentada.
- [x] Roadmap de desenvolvimento estabelecido.
- [x] Critérios de qualidade e estado de implementação definidos.
- [x] README e configurações de projeto alinhados às decisões atuais.

## 11. Entregável da fase

Ao final desta fase, o ZenithOS possui uma definição técnica inicial coerente, uma plataforma-alvo, uma organização de repositório, um conjunto de decisões documentadas e critérios objetivos para avançar.

A próxima fase é a **Fase 1 — Arquitetura geral**, na qual serão especificadas as fronteiras entre ZBL, ZK, HAL e subsistemas, os contratos de inicialização e as interfaces críticas. Nenhum código de boot ou kernel deve ser iniciado antes de esses contratos estarem definidos.
