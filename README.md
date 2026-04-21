# FarmTech Solutions — Fase 2: irrigacao inteligente (ESP32 / Wokwi) + Ir além em R

Extensao do projeto da **Fase 1** ([`fase1/cap1`](../../fase1/cap1/README.md)): la o foco foi cadastro de talhoes (cafe e cana), area e insumos em Python e estatistica/clima em R. Aqui simulamos um **no IoT** que decide **ligar ou nao a bomba** (rele) com base em sensores substitutos e exporta telemetria para analise em R.

## Demonstracao em video

Link do YouTube (**nao listado**, ate 5 minutos):

`https://youtu.be/vFNnWY866Ec`

## Requisitos

- Conta gratuita em [Wokwi](https://wokwi.com/) para simular o projeto (importe a pasta `wokwi/` ou copie `diagram.json` + `sketch.ino` + `libraries.txt`).
- **R 4.2+** (sem pacotes extras obrigatorios; usa apenas `stats` e `utils` da base).

## Estrutura desta pasta

| Caminho                                                      | Descricao                                                                                                                                                                                       |
| ------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [`wokwi/diagram.json`](wokwi/diagram.json)                   | Circuito Wokwi (ESP32, botoes N/P/K, LDR, DHT22, rele). **Importante:** use `esp:D21`, `esp:D2`, etc.; `esp:21` sem o `D` nao liga. Este DevKit **so tem** `GND.1` e `GND.2` (nao use `GND.3`). |
| [`wokwi/sketch.ino`](wokwi/sketch.ino)                       | Firmware Arduino para ESP32.                                                                                                                                                                    |
| [`wokwi/libraries.txt`](wokwi/libraries.txt)                 | Dependencias do gerenciador de bibliotecas (DHT).                                                                                                                                               |
| [`data/telemetria_exemplo.csv`](data/telemetria_exemplo.csv) | Amostras para rodar o script R sem depender do simulador.                                                                                                                                       |
| [`r_app/irrigacao_decisao.R`](r_app/irrigacao_decisao.R)     | **Ir além:** estatistica descritiva + regressao logistica + regra por quantis.                                                                                                                  |
| [`docs/circuito.svg`](docs/circuito.svg)                     | Diagrama de ligacoes (complementar aos prints do Wokwi).                                                                                                                                        |

**Entrega FIAP:** inclua **capturas de tela** do Wokwi mostrando o circuito montado em `docs/` (ex.: `docs/wokwi-print.png`) e referencie-as abaixo. O SVG serve como resumo; o enunciado pede imagens do circuito na plataforma — use prints reais do simulador.

### Imagens do circuito (Wokwi)

Esquema de referencia (vetorial):

![Esquema de ligacoes](docs/circuito.svg)

**Adicionar pelo grupo:** capture um print do editor Wokwi (`docs/wokwi-circuito.png`) e inclua no README, por exemplo:

`![Circuito Wokwi](docs/wokwi-circuito.png)`

## Pinagem e convencoes

| Funcao                        | GPIO | Observacao                                                                                                                                                                                                               |
| ----------------------------- | ---- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Botao N (nutriente)           | 13   | `INPUT_PULLUP`; **pressionado = LOW = adequado** (1 no CSV).                                                                                                                                                             |
| Botao P                       | 12   | Idem.                                                                                                                                                                                                                    |
| Botao K                       | 14   | Idem.                                                                                                                                                                                                                    |
| LDR (proxy pH)                | 34   | Modulo **`wokwi-photoresistor-sensor`**: ligar **AO** ao **GPIO 34**, **VCC** a 3V3 e **GND** ao GND (o modulo ja inclui o divisor com 10 kΩ). No Wokwi, clique no sensor e ajuste **lux** / luz para mudar o `pH(sim)`. |
| DHT22 (proxy umidade do solo) | 21   | `DHTesp` (“DHT sensor library for ESPx”); **DATA no GPIO 21** (`esp:D21`) com **pull-up 10 kΩ** para 3V3; no Wokwi ajuste umidade/temperatura pelo painel do componente.                                                 |
| Rele (bomba)                  | 2    | No **Wokwi Relay Module** (npn padrao), **IN em LOW** aciona o caminho **COM–NO**; o firmware usa **LOW = bomba ligada**.                                                                                                |

## Cultura e fundamentacao (cafe)

Mantemos **cafe** como na Fase 1. Em condicoes reais, o pH desejado na rizosfera costuma ficar em torno de **5,5 a 6,5** quando se busca boa disponibilidade de nutrientes; faixas mais amplas podem ser usadas com solo bem manejado. O grupo documenta aqui a **simulacao**:

- **N, P, K** sao **binarios** (botao pressionado = nutriente em faixa adequada).
- **LDR**: leitura analogica media mapeada linearmente para **pH simulado entre 4,0 e 8,0** (monotonico com o ADC; e apenas um proxy didatico).
- **DHT22**: usa **umidade relativa (%)** lida no simulador como **proxy de umidade do solo**.

### Ligacao NPK com o pH (exigencia do enunciado)

- Se **N, P e K** estao todos adequados (tres botoes pressionados), a faixa de pH aceita para **permitir irrigar** e **5,0 a 7,0** (janela mais ampla).
- Se **qualquer** nutriente estiver inadequado, a faixa passa a **5,5 a 6,5** (janela **mais restrita**), simulando a necessidade de corrigir desequilibrios antes de uma irrigacao “cega”.

### Umidade e bomba (histerese)

- Se a umidade (proxy) estiver **abaixo de 45%**, o sistema **pode** ligar a bomba **desde que** o pH esteja na faixa valida.
- Com a bomba ligada, ela so desliga por umidade quando passar de **55%** (histerese para evitar oscilacao).
- Se o pH sair da faixa valida, a bomba **e desligada** imediatamente.

## Fluxo de dados para o R (Ir além)

```mermaid
flowchart LR
  ESP[ESP32_Wokwi]
  Mon[Monitor_Serial]
  CSV[data/telemetria.csv]
  Rscript[r_app/irrigacao_decisao.R]
  ESP --> Mon
  Mon -->|copiar_prefixo_CSV| CSV
  CSV --> Rscript
```

No **Monitor Serial**, cada ciclo imprime uma linha legivel e uma linha com prefixo `CSV;` seguida de:

`umidade,ph_sim,N,P,K,bomba`

Copie apenas os valores **sem** o prefixo `CSV;` para montar um arquivo `.csv` (ou use o arquivo de exemplo em `data/`).

## Como simular no Wokwi

1. Crie um novo projeto **ESP32** no Wokwi.
2. Copie o conteudo de [`wokwi/diagram.json`](wokwi/diagram.json) e [`wokwi/sketch.ino`](wokwi/sketch.ino).
3. Adicione as bibliotecas listadas em [`wokwi/libraries.txt`](wokwi/libraries.txt) (Menu _Manage Libraries_ ou arquivo equivalente no editor).
4. Inicie a simulacao; abra o **Serial Monitor** (115200 baud).
5. Interaja com botoes, **lux / luz no modulo fotoresistor** (painel ao clicar no sensor) e **sliders do DHT22** para ver o rele mudar de estado.

**Nota:** a documentacao do Wokwi recomenda bibliotecas DHT especificas para ESP32 em alguns casos. Se a compilacao falhar, tente a biblioteca indicada em [DHT22 no ESP32 (Wokwi)](https://docs.wokwi.com/parts/wokwi-dht22).

## Como executar o R (Ir além)

Na pasta `fase2/cap1`:

```bash
Rscript r_app/irrigacao_decisao.R
```

O script:

1. Le `data/telemetria_exemplo.csv` (caminho resolvido a partir de `r_app/`, igual ao padrao da Fase 1 com `--file=`).
2. Exibe `summary` e estatisticas basicas (media, desvio, mediana, min, max) de **umidade** e **pH simulado**.
3. Calcula uma decisao **heuristica estatistica**: umidade abaixo do **primeiro quartil** do conjunto **e** pH na faixa condicionada ao NPK (mesma ideia do firmware, mas com limiar de seca **adaptativo** aos dados).
4. Ajusta uma **regressao logistica** `bomba_esp ~ umidade + ph_sim + N + P + K` usando a coluna `bomba_esp` (rotulo copiado do firmware ou montado manualmente).
5. Imprime **probabilidade prevista**, decisao por limiar **0,5** e **percentual de concordancia** com `bomba_esp`.

A coluna `bomba_esp` representa o que o **ESP32 decidiu** (ou o que o grupo considera verdade para o exercicio). O R **nao controla** o hardware; ele **analisa** e propoe uma decisao data-driven para comparacao em relatorio.

## Relacao com a Fase 1

- Mesma linha de produto (**FarmTech**) e mesma cultura de referencia principal (**cafe**).
- A Fase 1 quantifica **area** e **insumos**; a Fase 2 modela **automacao de irrigacao** com sensores simulados e decisao documentada.
- O script R da Fase 1 permanece em `fase1/cap1/r_app/`; o da Fase 2 e independente e focado em **telemetria / bomba**.

## Licenca de uso

Projeto academico FIAP / FarmTech Solutions — uso educacional.
