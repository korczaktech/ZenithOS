# VFS — Virtual Filesystem

## Responsabilidade

VFS separa caminhos e operações de arquivos dos detalhes de cada filesystem e dispositivo de bloco. Um filesystem publica callbacks de lookup, create, remove, read, write e list. VFS mantém mounts e descritores.

## Contrato

- Mount table estática de até quatro mounts.
- Paths absolutos, com normalização estrita; ponto, ponto-ponto, barras duplicadas, caracteres de controle e traversal são rejeitados.
- O mount mais específico que corresponda ao prefixo do caminho é escolhido.
- Até 32 handles abertos simultaneamente; IDs monotônicos e não nulos.
- Flags Read, Write e Create. Create exige Write.
- read/write atualizam a posição apenas após sucesso; seek aceita início, posição atual e fim.
- stat, create, remove e read_directory são operações de caminho.
- Unmount é recusado enquanto houver handles ativos para aquele mount.
- Callbacks são síncronos e executados dentro da seção crítica VFS. Um backend não pode bloquear aguardando outro thread nem reentrar no VFS.

## Limites atuais

VFS ainda não possui cache de páginas, cache de dentries, file mapping, async I/O, diretórios genéricos mutáveis, permissões/capabilities, syscalls ou descritores por processo. O diretório raiz e a hierarquia efetiva são fornecidos pelo filesystem montado. A implementação inicial é adequada ao backend síncrono e single-core atual.
