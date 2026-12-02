# ZenithFS v1 — Formato em disco

## Parâmetros

- Magic superblock: ZENITHFS.
- Magic metadata: ZENITHMD.
- Versão: 1.
- Tamanho de setor: 512 bytes.
- Metadados redundantes: 6 setores por slot.
- Máximo: 32 entradas no diretório raiz.
- Nomes: ASCII permitido, 1–47 bytes.

## Layout fixo

| LBA | Conteúdo |
|---:|---|
| 0 | Superblock A |
| 1 | Superblock B |
| 2–7 | Metadata slot A |
| 8–13 | Metadata slot B |
| 14..N-1 | Área de dados |

Cada superbloco guarda versão, tamanho de setor, capacidade exata do dispositivo, LBA dos dois slots, tamanho dos slots, início da área de dados, geração, slot ativo e CRC32. O CRC do superbloco é calculado com seu campo CRC zerado.

Cada imagem de metadados contém header com magic, versão, tamanho, geração, quantidade de entradas, tamanho de entrada e CRC32, seguido por 32 entradas. Uma entrada armazena nome, tamanho lógico, LBA inicial, quantidade de setores, CRC32 do conteúdo e flags reservadas.

## Commit e recuperação

1. Encontrar extent contíguo livre sem sobrescrever o extent da versão atual.
2. Copiar os dados antigos, aplicar a escrita e gravar o novo extent.
3. Executar flush do dispositivo.
4. Gravar a imagem completa no slot de metadados inativo, com geração incrementada.
5. Executar flush.
6. Gravar o superbloco redundante que aponta para o novo slot e geração.
7. Executar flush; só então a nova geração passa a ser ativa em memória.

No mount, os dois superblocos são verificados. Para cada um, o slot indicado é carregado e validado; vence a maior geração que passe em todos os checks. Um superbloco inválido ou uma metadata image inválida é ignorado. Se nenhum par for válido, mount retorna Corrupt.

## Integridade

CRC32 IEEE (polinômio refletido 0xEDB88320) cobre superblocos, imagem de metadados e bytes lógicos de cada arquivo. O conteúdo é verificado antes de cada leitura. CRC não é assinatura e não impede adulteração maliciosa.

## Limites

Sem diretórios aninhados, rename, hard links, symlinks, ACL, timestamps, journaling de dados, compressão, criptografia, wear leveling ou compatibilidade externa. Extents são contíguos e copy-on-write precisa de espaço adicional. O backend deve garantir semântica real de flush para que a ordem de commit seja durável.
