# Fase 12 — Sistema de arquivos

**Estado:** concluída e validada pela CI no workflow #303 (build, 12 testes CTest, QEMU/OVMF e GDB).

## Objetivo

Entregar a camada de armazenamento de arquivos do kernel: contrato de dispositivo de bloco, VFS independente do formato, ZenithFS como filesystem nativo e recuperação de metadados após interrupção de uma atualização.

## Entregáveis

- [x] Interface de dispositivo de bloco baseada em LBA, setores de 512 bytes, leitura, escrita e flush.
- [x] VFS com tabela de mounts, resolução de caminhos, descritores de arquivo, read/write/seek/stat/create/unlink/readdir.
- [x] ZenithFS v1 com superblocos redundantes, duas cópias de metadados e gerações monotônicas.
- [x] CRC32 para superblocos, metadados e conteúdo de arquivos.
- [x] Atualização copy-on-write: dados e metadados são gravados antes da publicação do novo superbloco.
- [x] Seleção da última geração válida no mount e preservação da geração anterior em falha de commit.
- [x] Testes host-side para contrato de bloco, operações VFS/ZenithFS, remount e falha de escrita durante commit.
- [x] Autoteste integrado ao boot com dispositivo de bloco RAM.
- [x] Build, 12 testes CTest, boot QEMU/OVMF e GDB aprovados na CI (workflow #303).

## Interfaces

- include/zenith/storage/block.hpp: BlockDevice, read_blocks, write_blocks, flush.
- include/zenith/filesystem/vfs.hpp: API VFS e operações de filesystem.
- include/zenith/filesystem/zenithfs.hpp: format, mount, unmount, operations, statistics.
- kernel/filesystem/vfs/vfs.cpp: mounts e handles.
- kernel/filesystem/zenithfs/zenithfs.cpp: formato em disco, integridade e recuperação.

## Formato ZenithFS v1

- Setor lógico fixo de 512 bytes.
- LBA 0 e 1: superblocos independentes, cada um apontando para uma geração e um slot de metadados.
- LBA 2–7: slot A de metadados; LBA 8–13: slot B.
- LBA 14 em diante: extents de dados.
- Até 32 arquivos no diretório raiz; nome ASCII de 1–47 caracteres (A-Z, a-z, 0-9, ponto, underscore e hífen).
- Extents contíguos; tamanho lógico e CRC32 são armazenados por arquivo.
- A atualização aloca um novo extent, grava os dados e o slot de metadados inativo, executa flush e só então publica o novo superbloco. A geração anterior continua válida se o commit não for publicado.
- Leitura verifica o CRC32 do arquivo antes de entregar dados.

## Critérios de aceitação

1. Build freestanding sem warnings.
2. Testes de bloco verificam limites LBA e transferência de setores.
3. Testes VFS verificam mounts, descritores, permissões de leitura/escrita, seek e diretório raiz.
4. Testes ZenithFS verificam formatação, criação, escrita, leitura, CRC, remount e remoção.
5. Falha entre gravação de dados e publicação do superbloco preserva a última geração confirmada.
6. QEMU/OVMF executa formatação, mount, create, write, seek e read no boot.
7. GDB continua conectando e resolvendo símbolos do kernel.

## Limitações conhecidas

- O teste de boot usa RAM disk; não existe ainda driver físico SATA/AHCI, NVMe, virtio-blk ou USB mass storage.
- ZenithFS v1 só possui diretório raiz plano, até 32 arquivos e sem subdiretórios.
- Sem rename, hard links, symlinks, permissões persistentes, timestamps, journaling de dados ou quotas.
- Extents são contíguos. Copy-on-write exige espaço livre adicional durante cada atualização.
- O VFS tem 4 mounts, 32 handles e caminhos limitados a 95 caracteres.
- I/O é síncrono; o driver de bloco deve fornecer flush confiável.
- Não há syscalls de arquivos nem acesso por processos Ring 3; isso depende das fases 14–16.
- O CRC detecta corrupção acidental, não oferece autenticação criptográfica nem proteção contra adulteração deliberada.
- A implementação ainda não declara compatibilidade com FAT32 ou outros formatos externos.

A fase entrega uma infraestrutura de filesystem testável sobre qualquer backend que cumpra o contrato de bloco. A disponibilidade de armazenamento físico depende de um driver de bloco futuro.

## Resultado da validação

- Workflow: [ZenithOS Build #303](https://github.com/korczaktech/ZenithOS/actions/runs/46979145142).
- Build freestanding do kernel e bootloader aprovado.
- CTest: 12/12 testes aprovados, incluindo contrato de bloco, permissões VFS, CRC de conteúdo e recuperação após falha na publicação do superbloco.
- QEMU/OVMF: boot completo; o smoke test exigiu os marcadores de inicialização VFS e autoteste ZenithFS, cobrindo format, mount, create, write, seek, read, close e invariantes.
- GDB remoto: conexão e resolução dos símbolos do kernel aprovadas.

O backend usado no autoteste de boot é um RAM disk estático. A validação comprova o VFS e o formato ZenithFS através do contrato de bloco, mas não comprova compatibilidade com controladores ou discos físicos.
