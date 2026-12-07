# Mini SO de Controle — Estacionamento

Trabalho Final de Sistemas Operacionais II. Aluno identificado: Guilherme Emanuel Oliveira Guimaraes. Complete os dados dos demais integrantes na apresentação e na identificação do relatório.

O estacionamento é simulado em espaço de usuário. Uma entrada ou saída aceita libera logicamente a cancela para uma passagem e atualiza a ocupação. O sistema começa vazio a cada execução.

## Compilar e executar

Em Linux, com GCC ou Clang, Make e a biblioteca padrão de C:

```sh
make
./mini_so
```

A compilação usa C11 e `-pthread`. O executável usa `config.txt` e `eventos.log` no diretório atual. Para indicar caminhos diferentes, use:

```sh
./mini_so caminho/config.txt caminho/eventos.log
```

O arquivo de log é criado no diretório indicado. Esse diretório precisa existir e ser gravável. O programa acrescenta registros ao log existente. Use um nome novo para começar um teste com um log vazio. `make clean` remove somente o executável.

## Menu e teste rápido

| Comando | Ação |
|---|---|
| `1` | Simula um veículo entrando. Se estiver cheio, bloqueia a entrada. |
| `2` | Simula um veículo saindo. Se estiver vazio, bloqueia a saída. |
| `3` | Mostra a ocupação, as vagas livres e as amostras processadas pelo monitor. |
| `0` ou fim de entrada | Encerra as tarefas, drena as filas e fecha o log. |

Com a capacidade padrão de 2, digite `3, 1, 1, 1, x, 2, 3, 0`, um comando por linha. Espere um segundo antes da segunda consulta para observar os registros periódicos. A terceira entrada deve ser negada, `x` deve ser rejeitado e a ocupação final deve ser 1/2. Em outro terminal, acompanhe com `tail -f eventos.log`.

Para reproduzir os mesmos comandos sem digitação interativa:

```sh
{ printf '3\n1\n1\n1\nx\n2\n'; sleep 1; printf '3\n0\n'; } |
  ./mini_so config.txt reproducao.log
```

## Configuração

`capacidade` aceita inteiros de 1 a 1000. `intervalo_ms` aceita inteiros de 100 a 60000. As duas chaves são obrigatórias e únicas. As linhas vazias ou iniciadas por `#` são ignoradas. Valores inválidos encerram o programa antes de criar as tarefas. O log é aberto com permissão `0600`, em modo de acréscimo e com trava exclusiva durante a execução. O caminho final do log deve apontar para um arquivo regular, sem link simbólico ou hard links. Use um caminho diferente do arquivo de configuração.

## Organização

- `src/main.c`: menu, ciclo de vida, monitor periódico, controlador e gravador.
- `src/queue.c` e `src/queue.h`: filas circulares FIFO com mutex e condições de cheia/vazia.
- `src/config.c` e `src/config.h`: leitura limitada e validação.
- `exemplos/eventos.log` e `exemplos/terminal.txt`: arquivos da execução de teste incluída.
- `Relatorio_Mini_SO.pdf`: relatório técnico.

## Demonstração de 6 a 7 minutos

1. **0:00–0:50** — Apresente o cenário, compile com `make` e mostre os dois parâmetros no `config.txt`.
2. **0:50–2:20** — Rode o menu. Consulte o estado, registre duas entradas e mostre o bloqueio da terceira. Digite `x` e mostre a rejeição.
3. **2:20–3:30** — Registre uma saída e consulte o estado novamente. Abra o log e aponte as amostras periódicas, os eventos negados e os horários.
4. **3:30–5:20** — Use o diagrama do relatório para explicar as três threads, as filas FIFO e por que o mutex, as condições e a posse exclusiva da ocupação evitam corridas.
5. **5:20–6:30** — Encerre com `0` e mostre o registro final. Explique as decisões e a contribuição real de cada integrante.
