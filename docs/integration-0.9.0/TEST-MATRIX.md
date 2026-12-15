# Matriz de qualificação — WhateverXe-Enhanced 0.9.0-RC1

## Fonte compilada na CI854 e contagem consolidada

**Fonte compilada: `77e94e9217e7854c480b68229769d369e4f6367b`.** As [CI853](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140) e [CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586) concluíram com sucesso. A matriz detalhada usa somente os artifacts da **CI854** e o artifact ThreadSanitizer da **Engineering Quality 762**, todos com esse mesmo SHA. A CI853 não é somada para duplicar a cobertura.

| Medida | Resultado verificado |
| --- | ---: |
| Inventário do runner | 384 modos |
| Relatórios/invocações consolidados | 13 |
| Execuções de modos aprovadas nos relatórios | 320 |
| Modos distintos aprovados ao menos uma vez | 318 |
| Modos sem execução/aprovação neste conjunto | 66 |
| Falhas registradas | 0 |
| Omissões obrigatórias registradas | 0 |
| Suíte principal | 294 aprovados; 90 omitidos por pré-requisitos; nenhum não selecionado |
| Seleção obrigatória da suíte principal | **79/79 modos aprovados**, correspondentes aos 79 padrões `--require` preservados |
| Replays nativos de display | **13/13 aprovados** |
| Replay nativo de multimídia | **1/1 aprovado**, `tgl_vdenc_native` |

Os 90 skips da suíte principal não são apagados: 24 desses modos foram executados e aprovados em invocações adicionais; os 66 restantes continuam sem execução. As duas aprovações repetidas entre relatórios explicam a diferença entre 320 execuções e 318 modos distintos. A contagem é de modos registrados, não de assertions, combinações internas, frames, cobertura de linhas ou testes físicos.

O CSV completo da entrega preserva **4.992 observações de modo** (13 inventários de 384), com SHA de fonte, workflow, artifact, relatório e hash, status, pré-requisitos, omissões, estágios, códigos de saída e duração. O JSON de qualificação e a evidência de proveniência registram os quatro artifacts selecionados. Relatórios históricos, mutantes locais e resultados de outros SHAs não foram incluídos nesses totais.

## Reproduzir as observações do CSV

Baixe os quatro ZIPs originais abaixo para um mesmo diretório, preservando
seus nomes. Salve o bloco Python desta seção em um arquivo temporário
`gerar_matriz_ci854.py` e execute:

```sh
python3 gerar_matriz_ci854.py DIRETORIO_DOS_ZIPS matriz-ci854.csv
```

O programa usa somente a biblioteca padrão. Confere o SHA-256 dos quatro
artifacts, lê os 13 caminhos fixados e exige o mesmo inventário de 384 modos
em cada relatório. O CSV só é criado depois de validar as **4.992 observações**,
**320 aprovações**, **318 modos distintos aprovados** e **66 modos sem execução**.
O caminho de saída deve ser novo; arquivos existentes não são sobrescritos.

Os campos ausentes são preservados como `null` nas colunas JSON;
`job_json` conserva o registro completo de cada modo. `required_skip`
reproduz `summary.required_skips`: o esquema original não registra um booleano
de obrigatoriedade para cada modo aprovado. A comprovação dos 79/79 modos
obrigatórios permanece vinculada ao comando e ao log da suíte principal.

Esta geração reproduz as observações e sua proveniência. A ordem e a
serialização são determinísticas neste procedimento, mas **não se declara
igualdade com o SHA-256 do CSV histórico**. Os ZIPs e JSONs originais continuam
identificados por seus próprios hashes.

| Nome do ZIP | Origem fixa |
| --- | --- |
| `Test-results.zip` | [CI854 — artifact 16853783582](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) |
| `Native-replays-display.zip` | [CI854 — artifact 16853174900](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853174900) |
| `Native-replays-media.zip` | [CI854 — artifact 16854686552](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16854686552) |
| `thread-sanitizer.zip` | [Engineering Quality 762 — artifact 16852588425](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/artifacts/16852588425) |

```python
import csv
import hashlib
import io
import json
import sys
import zipfile
from collections import Counter
from pathlib import Path

SOURCE = "77e94e9217e7854c480b68229769d369e4f6367b"
CI, EQ = 49484658586, 49484658559
MAIN = """
ccs-pixel-shader-replay ccs0-forcewake-replay
media-irq-replay media-routing-replay media-surface-replay
tests/run-5oxy1rph upstream087-h264-pitch
upstream087-heap-monterey upstream087-heap-ventura upstream087-replays
""".split()
ARTIFACTS = [
    (CI, 16853783582, "Test-results",
     "ae3b263fdee95bea041c5952ce95d4c68b720d5f199a2c279fa35a56c1bf1221", MAIN),
    (CI, 16853174900, "Native-replays-display",
     "0cdadd54baf70846d66b50f4828b4cbb3a3264075db53ff0b3236fd7308c9ba5", ["replays"]),
    (CI, 16854686552, "Native-replays-media",
     "229a7827635e91f9caaaafefd064f28b27ac6d353e343536c42bfc3e156ac9d7", ["replays"]),
    (EQ, 16852588425, "thread-sanitizer",
     "77d3ca93cb93031185505a41d38d014fce871d0bed416edebf3d3cfd7f941193", ["scanout-tsan"]),
]
FIELDS = (
    "index source_revision workflow_run_id artifact_id artifact_name report_id "
    "source_report report_schema report_sha256 mode kind status requires_json "
    "missing_json required_skip has_recorded_stages stages_json "
    "return_codes_json failed_stage seconds job_json"
).split()
STATES = ("passed", "failed", "skipped", "not_selected")

def check(condition, message):
    if not condition:
        raise SystemExit(message)

def packed(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"))

check(len(sys.argv) == 3, "Usage: python3 gerar_matriz_ci854.py ZIP_DIR NEW.csv")
source_dir, target = map(Path, sys.argv[1:])
rows, seen, total = [], set(), Counter()
passed, executed, inventory = set(), set(), None
required_skip_count = 0
for run_id, artifact_id, name, digest, folders in ARTIFACTS:
    archive_bytes = (source_dir / (name + ".zip")).read_bytes()
    check(hashlib.sha256(archive_bytes).hexdigest() == digest, f"Wrong ZIP: {name}")
    with zipfile.ZipFile(io.BytesIO(archive_bytes)) as archive:
        for folder in folders:
            member = folder + "/results.json"
            report_id = f"{artifact_id}:{member}"
            check(archive.namelist().count(member) == 1, f"Missing/duplicate: {report_id}")
            raw = archive.read(member)
            report = json.loads(raw)
            check(report["schema"] == 2, f"Wrong schema: {report_id}")
            jobs, summary = report["jobs"], report["summary"]
            check(isinstance(jobs, dict) and len(jobs) == 384, report_id)
            if inventory is None:
                inventory = set(jobs)
            check(set(jobs) == inventory and report_id not in seen, report_id)
            counts = Counter(job["status"] for job in jobs.values())
            check(set(counts).issubset(STATES), f"Unknown status: {report_id}")
            failed = {mode for mode, job in jobs.items() if job["status"] == "failed"}
            skipped = {mode: job["missing"] for mode, job in jobs.items()
                       if job["status"] == "skipped"}
            check(counts["passed"] == summary["passed"]
                  and counts["not_selected"] == summary["not_selected"]
                  and failed == set(summary["failed"]) and skipped == summary["skipped"]
                  and summary["fully_executed"] is False, f"Summary mismatch: {report_id}")
            seen.add(report_id)
            total.update(counts)
            passed.update(mode for mode, job in jobs.items() if job["status"] == "passed")
            executed.update(mode for mode, job in jobs.items() if job.get("stages"))
            required_skip_count += len(summary["required_skips"])
            meta = [SOURCE, run_id, artifact_id, name, report_id, member,
                    report["schema"], hashlib.sha256(raw).hexdigest()]
            for mode, job in sorted(jobs.items()):
                stages = job.get("stages")
                codes = None if stages is None else [s["returncode"] for s in stages]
                rows.append([
                    len(rows) + 1, *meta, mode, job["kind"], job["status"],
                    packed(job.get("requires")), packed(job.get("missing")),
                    mode in summary["required_skips"], bool(stages),
                    packed(stages), packed(codes), job.get("failed_stage"),
                    job.get("seconds"), packed(job),
                ])

check(len(seen) == 13 and len(rows) == 4992 and len(inventory) == 384, "Wrong inventory")
check(tuple(total[state] for state in STATES) == (320, 0, 90, 4582)
      and len(passed) == 318 and len(inventory - passed) == 66
      and len(inventory - executed) == 66 and required_skip_count == 0, "Wrong totals")
with target.open("x", encoding="utf-8", newline="") as stream:
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(FIELDS)
    writer.writerows(rows)
print("13 reports; 4992 observations; 320 passes; 318 unique; 66 unexecuted")
```

## Relatórios da fonte compilada na CI854

| Artifact / relatório | Passed | Failed | Skipped | Not selected | Required skips |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Test-results / ccs-pixel-shader-replay/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / ccs0-forcewake-replay/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / media-irq-replay/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / media-routing-replay/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / media-surface-replay/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / tests/run-5oxy1rph/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 294 | 0 | 90 | 0 | 0 |
| [Test-results / upstream087-h264-pitch/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / upstream087-heap-monterey/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / upstream087-heap-ventura/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 1 | 0 | 0 | 383 | 0 |
| [Test-results / upstream087-replays/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582) | 3 | 0 | 0 | 381 | 0 |
| [Native-replays-display / replays/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853174900) | 13 | 0 | 0 | 371 | 0 |
| [Native-replays-media / replays/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16854686552) | 1 | 0 | 0 | 383 | 0 |
| [thread-sanitizer / scanout-tsan/results.json](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/artifacts/16852588425) | 1 | 0 | 0 | 383 | 0 |

`fully_executed=false` permanece nos relatórios: a suíte principal omite modos sem requisitos e os replays selecionam subconjuntos do inventário. Esse campo não é convertido em aprovação integral. Um modo `not_selected` não é um teste executado; um skip conserva o motivo original. O resultado por estágio permanece disponível no CSV e nos JSONs originais.

## Gates e verificações complementares

| Verificação | Resultado da fonte final | Alcance / limite |
| --- | --- | --- |
| DEBUG / RELEASE, stack e manifests | Aprovados na CI854 | macOS 26.7.3 (`25G342`), x86_64, Xcode 26.6 (`17F113`), Apple Clang 21.0.0, SDK 26.5. Compilação não é execução da GPU. |
| Integridade dos pacotes | Aprovada | ZIP/CRC, versão, SHA de origem, 166 entradas rastreadas por configuração, SHA-256, UUID executável/dSYM e comparação de dez seções runtime do RELEASE. [Auditoria completa](ARTIFACTS.md). |
| E6 color e gamma | Normal/NDEBUG aprovados sob Clang + ASan/UBSan; 14 mutantes distintos, 28 detecções esperadas | Sete color + sete gamma por variante. Erro de compilação/sanitizador não é aceito como detecção semântica. [Revisão E6](E6-REVIEW.md). |
| Diagnósticos E6 / Compat | 59 testes aprovados nos cinco modos | Parsers, modelos, coletores e versões; os probes não foram executados no Acer. |
| Boot-args / no-eDP | 66 opções e 63 grafias removidas conferidas; 27.649 entradas no-eDP e seis controles aprovados | Namespace/semântica preservados. `-wex-no-edp` continua restrito ao caso Tiger Lake. |
| Instalação de painel / TC / frontend | Modos aplicáveis aprovados | Painel paths e transaction em normal/NDEBUG; TC mode, caller alt boot e frontend com controles negativos preservados. [Correções](REVIEW-CORRECTIONS.md). |
| Diagnósticos Metal e lógica de host | Compilação e self-test de host aprovados | Não é execução da candidata no kernel nem certificação do Metal físico. |
| Scanout layout, candidata / CI829 | Ambos compilados | A capability/layout foi consultada; o replay nativo original de scanout não executou. |
| Auditoria ABI HDMI | Job aprovado; cobertura parcial | Três símbolos de referência do framebuffer coincidentes. AppleHDA/controlador indisponíveis ou não suportados no host; ativação e hardware são false. Não aprova áudio HDMI físico. |
| Auditoria de segurança do pacote | Job aprovado; inventário dos dois ZIPs consistente | Trivy 0.76.2 sem vulnerabilidades reportadas; o SBOM tem zero componentes reconhecidos. Não é auditoria integral de vulnerabilidades da kext. |
| Engineering Quality 761 / 762 | Ambas aprovadas nos seis jobs obrigatórios | CodeQL C++/Python, Actionlint/Zizmor, Clang-Tidy/Cppcheck, benchmark e TSan. [Qualidade](STATIC-ANALYSIS.md). |
| Clang-Tidy / Cppcheck / Qodana 76 | Gates aprovados no escopo das oito unidades de host | Qodana: zero resultados no SARIF principal e nas oito unidades; controles negativos e limites de escopo preservados. |
| ThreadSanitizer 762 | Normal/NDEBUG aprovados, quatro detecções semânticas | Um modo selecionado, também incluído na contagem consolidada; CSB/recorder e publicação de scanout com fronteiras de host. |
| Clang analyzer da kext | Dez diagnósticos em kern_xe; zero em host/start | Mesmos dez hashes e caminhos da CI844 após normalizar coordenadas. Nenhum diagnóstico novo ou removido nessa comparação; não é zero warnings. |
| DeepSource `d5c01f61` | **C/C++ e Python reprovados; Secrets aprovado** | Sem exportação integral ou nova contagem global verificada para esse run. Não reutilizar totais históricos. |
| CodeRabbit | Nenhuma nova revisão automática de `77e94e9` | PR permanece draft. Achados da revisão anterior foram tratados; conclusão do bot não equivale a aprovação integral. |
| PVS-Studio / OpenSSF Scorecard | Não executados | Condições opcionais preexistentes preservadas; não contabilizados como aprovação. |
| Tahoe 19 / WebGL1 e WebGL2 | **Gate reprovado**, `context-lost` na candidata e no controle exato CI829 | Mesmo runner Apple Paravirtual Device; `webgl.stdout` e `summary.json` idênticos. Canvas2D passou. [Evidências e limites](WEBGL-QUALIFICATION.md). |
| Acer / qualidade visual / aceleração física | **Não executado** | [Roteiro A/B/A preparado](ACER-PHYSICAL-VALIDATION.md); gradientes, banding, ST1/ST2, gamma/LUT, HiDPI, transparências, saídas, vídeo e estabilidade permanecem pendentes. |

## Omissões atuais preservadas

O replay `display13_scanout_native` continua `blocked_missing_pinned_original_inputs`: os donors originais exigidos (`c004fc1a…` / `bd1a21f5…`) não estão disponíveis. O payload público do Graphics 0.4.6 não substitui essas identidades. A compilação do adapter de layout na candidata e na CI829 não preenche essa execução ausente. Esse modo é opcional na seleção existente; não integra os 13 replays obrigatórios de display.

Os modos abaixo não tiveram qualquer estágio de execução neste conjunto. Os motivos são a união dos motivos registrados; sua origem por relatório e os requisitos ficam preservados no CSV/JSON. `requires_json=null` significa campo ausente no report original, não ausência de requisito.

| Modo | Motivos registrados |
| --- | --- |
| `adls_clock_native_native` | donor |
| `adls_ddi_power_native` | donor |
| `adls_donor_native` | donor |
| `adls_panel_pwm_native` | donor |
| `bigsur_pmap_native` | BigSur, hde_source |
| `display13_agdc_native` | donor |
| `display13_alt_boot_native` | donor |
| `display13_aux_native` | donor |
| `display13_boot_handoff_native` | donor |
| `display13_boot_resource_native` | accelerator, donor |
| `display13_combo_clock_native` | donor |
| `display13_ddc_native` | donor |
| `display13_panel_runtime_native` | donor |
| `display13_port_wait_native` | donor |
| `display13_retirement_native` | donor |
| `display13_scanout_native` | accelerator, donor, wex_release |
| `display13_sst_native` | donor |
| `display13_tc_native_native` | donor |
| `display13_tc_preparation_native` | donor |
| `display13_training_lease_native` | donor |
| `dsi_aperture_adapter_native` | donor |
| `dsi_apple_adapter_native` | donor |
| `dsi_apple_timing_native` | donor |
| `dsi_backing_adapter_native` | accelerator |
| `dsi_backing_native` | accelerator |
| `dsi_boot_probe_native` | donor |
| `dsi_native_cache_native` | donor |
| `dsi_native_mode_native` | donor |
| `dsi_path_disposal_native` | donor |
| `dsi_port_adapter_native` | donor |
| `dsi_surface_native` | donor |
| `dsi_update_dispatch_native` | donor |
| `host_power_native` | hde_source, host |
| `monterey_pmap_native` | Monterey, hde_source |
| `sequoia_pmap_native` | Sequoia, hde_source |
| `small_gt_urb_native` | accelerator |
| `sonoma_pmap_native` | Sonoma, hde_source |
| `tahoe_pmap_native` | Tahoe, hde_source |
| `tgl_agdc_port_status_native` | donor |
| `tgl_aux_native_native` | donor |
| `tgl_boot_power_native` | donor |
| `tgl_ccs_alignment_native` | accelerator, ccs_records |
| `tgl_completion_cache_native` | accelerator |
| `tgl_cps_color_pipe_native` | accelerator |
| `tgl_disable_native_native` | donor |
| `tgl_dkl_signal_native` | donor, linux_tables |
| `tgl_ff_dop_native` | accelerator |
| `tgl_ff_mode_native` | accelerator |
| `tgl_gt2_urb_native` | accelerator |
| `tgl_hdmi_wiring_native` | donor |
| `tgl_mode_native_native` | donor |
| `tgl_object_preemption_native` | accelerator |
| `tgl_object_selector_native` | accelerator |
| `tgl_outer_flush_native` | accelerator |
| `tgl_pcode_edram_native` | pcode_donor |
| `tgl_power_fuses_native` | donor |
| `tgl_recovery_native` | accelerator, ioaccel |
| `tgl_render_flush_native` | accelerator |
| `tgl_reset_poll_native` | accelerator |
| `tgl_rpcs_native` | accelerator |
| `tgl_semaphore_tlb_native` | accelerator |
| `tgl_tc_mode_native` | donor |
| `tgl_tc_native_native` | donor |
| `tgl_tlb_preparser_native` | accelerator |
| `ventura_pmap_native` | Ventura, hde_source |
| `xelp_forcewake_irq_native` | accelerator |

## Histórico oficial CI843 / CI844 — preservado, fora da soma atual

Os resultados desta seção pertencem à fonte `dc5825b6af74cbba98bd9956e4feedb929987208`. Permanecem íntegros, mas não substituem os reports próprios de `77e94e9` acima.

| Verificação | Resultado confirmado | Evidência / alcance |
| --- | --- | --- |
| Workflows CI843 / CI844 | Concluídos com sucesso | [Push 843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044), [PR 844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153). |
| Suíte principal CI844 | 290 modos aprovados; zero falhas; zero skips obrigatórios; 90 modos ignorados por requisitos/insumos | [Test-results](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16848961102), `tests/run-n26rzxm_/results.json`; `fully_executed=false`. |
| Replays adicionais no job principal CI844 | Nove relatórios, onze execuções aprovadas, zero falhas | CCS, ForceWake, IRQ, roteamento, superfícies, H.264 SurfacePitch e replays upstream/heap Monterey/Ventura/Tahoe em Test-results. Relatórios separados da suíte principal. |
| Display nativo | 13/13 selecionados aprovados em ambas as CIs | [Resultados, donors e negativos](DISPLAY-REPLAY-FIX.md); 367 modos não selecionados no relatório de display. |
| Multimídia nativa separada | Replay VDEnc selecionado aprovado (1) | Job próprio da [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153); execução do consumidor com fronteiras modeladas, não codificação física. |
| E6 color/gamma | Normal e NDEBUG, Clang + ASan/UBSan; 13 mutantes distintos / 26 detecções | [E6](E6-REVIEW.md); sete mutantes color e seis gamma nesta fonte histórica. A fixture gamma posterior tem sete. |
| Diagnósticos E6 / Compat | 59 testes aprovados nos cinco modos selecionados | Parsers, coletores, modelo e versão; não são probes executados no Acer. |
| Boot-args / no-eDP | Namespace aprovado; 27.649 entradas no-eDP e seis mutantes | Nomes/aliases existentes preservados; `-wex-no-edp` restrito ao caso Tiger Lake documentado. |
| DEBUG / RELEASE e stack | Compilação e controles aprovados | Executáveis x86_64 e manifests auditados por configuração. |
| Auditoria de pacotes | Aprovada | ZIP/CRC, membros, versão, source receipts, UUID/dSYM e seções em [ARTIFACTS.md](ARTIFACTS.md). |
| Referência ABI HDMI | Job aprovado; cobertura parcial | AppleHDA ausente no runner; não implica áudio HDMI validado. |
| Engineering Quality 751 / 752 | Aprovados no escopo dos jobs obrigatórios | [751](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197037), [752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087); [triagem](STATIC-ANALYSIS.md). |
| Qodana 71 | Gate e publicação aprovados | [Execução](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197034); cobertura de host delimitada. |
| Clang analyzer | Relatório disponível, dez diagnósticos em kern_xe; não é zero warnings | [Origem, alcance e comparação com CI829](STATIC-ANALYSIS.md); diferenças de toolchain impedem atribuição por contagem isolada. |
| DeepSource | C/C++ e Python reprovados; Secrets aprovado | [Run dc5825b6](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/1a68c438-9633-4a5d-bbea-9be37620fed0/); não se declara triagem integral. |
| CodeRabbit | Achados examinados; sem aprovação global presumida | [Correções e limites](REVIEW-CORRECTIONS.md), [análise](STATIC-ANALYSIS.md). |
| Tahoe / WebGL1 e WebGL2 | `context-lost` em candidata e controle exato CI829 | [Tahoe 14](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150), [comparação](WEBGL-QUALIFICATION.md). Gate preservado, não aprovado. |

As quantidades descrevem **relatórios/seleções distintos**. Não são somadas aqui como uma contagem de modos únicos. O mesmo modo pode aparecer em uma suíte, ser ignorado por falta de donor e depois executar em um replay separado. A matriz detalhada da entrega deve conservar essas ocorrências e seus motivos, sem transformar omissão em aprovação.

## Checkpoints intermediários

A CI848 de `bc6e2ab` registrou 293 passes, uma falha no contrato do inventário NDEBUG e 90 skips. A expectativa dos dois nomes novos foi corrigida em `9d17132`, preservando os asserts. As CI849/850 foram canceladas por supersessão; a CI850 parou na etapa CPU. As CI851/852 de `660a5f2` também foram canceladas; a CI852 parou durante a qualificação dos donors, antes de CPU/build. Essas execuções não são artefatos de entrega nem aprovações transferidas. Os resultados de qualidade que terminaram nesses SHAs estão preservados em [STATIC-ANALYSIS.md](STATIC-ANALYSIS.md).

A fonte final conservou a produção de `660a5f2` e corrigiu a fronteira da fixture de training frontend. As CI853/854 executaram os contratos e produziram os pacotes próprios dessa revisão. A atualização documental posterior mantém produção, testes, ferramentas e workflows idênticos à fonte compilada.
