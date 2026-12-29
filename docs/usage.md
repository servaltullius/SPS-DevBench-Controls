# 입력과 운영

## 설치 방식

MO2에서 릴리스 ZIP을 설치하면 설명과 라이선스 파일도 모드에 들어간다. 자동 설치가 필요하면 `scripts/install.ps1`이 원본 DLL의 해시와 공용 잠금을 확인한 뒤 신규 모드 폴더에 DLL만 넣는다. 모드가 이미 설치되어 있으면 덮어쓰지 않는다. 프로필에서 활성화하는 단계는 MO2에서 관리한다. 아래 예시는 인스턴스를 바꾸지 않는 미리보기다.

```powershell
.\scripts\install.ps1 -Root $env:SPS_MO2_ROOT -Profile $profileName -Package $package -WhatIf
```

실제 설치 시에는 같은 인스턴스에 대해 직접 획득한 잠금 ID를 `-LockId`로 넘긴다. 게임과 MO2가 종료된 상태에서 실행한다. 복구가 필요하면 같은 잠금 절차를 지켜 해당 모드만 비활성화한다.

v1.1.0은 [호환 목록](../README.md)에 있는 모든 버전에 같은 DLL을 쓴다. 기존 버전과 동시에 활성화하지 않는다. 자동 설치 스크립트에서 실게임 기록이 없는 후보 ZIP을 시험할 때는 `-AllowCandidate`를 추가한다. 이 옵션을 써도 기록된 DLL 해시와 일치해야 한다.

## 공용 MO2 세션

빌드와 오프라인 검사는 MO2 없이 실행할 수 있다. 이 저장소의 선택적 게임 운영 스크립트는 해당 MO2의 `TOOLS\mo2-lock.ps1`, `TOOLS\devbench-bridge\devbench-bridge.exe` 및 SKSE 실행 항목을 사용한다. 다른 도구와 잠금을 공유할 수 있도록 인스턴스에서 운영하는 잠금 도구를 사용한다. 이 도구가 없으면 스크립트는 중단된다. 다른 세션이 소유한 게임에 명령을 보내지 않는다.

`SPS_MO2_ROOT`에 Windows MO2 인스턴스 루트를 설정한다. 게임 파일의 기본 위치는 하위 `Stock Game\SkyrimSE.exe`이며 `SPS_GAME_EXE`로 바꿀 수 있다. 프로필은 이번 시험 대상과 일치해야 한다. 공용 대기열(`~/.claude/skills/pc-queue`)이 있는 PC에서는 잠금보다 게임 차례를 먼저 받는다. `python "$HOME\.claude\skills\pc-queue\scripts\pcq.py" take --game --minutes 30`이 표 번호(`id`)를 출력한다. 시작하지 못하거나 시험이 끝나면 `pcq.py release <표 번호>`로 돌려준다. 아래 명령을 단계별로 실행하며 각 응답과 종료 코드를 확인한다.

```powershell
$run = (Resolve-Path .\scripts\session.ps1).ProviderPath
$lock = Join-Path $env:SPS_MO2_ROOT 'TOOLS\mo2-lock.ps1'
$turn = @()  # 공용 대기열이 있는 PC에서는 아래에서 받은 번호로 @('-Turn', '<표 번호>')를 넣는다.
powershell.exe -NoProfile -File $run Status
$lease = powershell.exe -NoProfile -File $lock acquire -Owner "SPS-$PID" -Purpose 'SPS Controls validation' -Profile $profileName @turn | ConvertFrom-Json
if ($LASTEXITCODE -or !$lease.acquired) { throw 'No lease' }
$a = @('-Profile', $profileName, '-LockId', $lease.lock.id)
$launch = powershell.exe -NoProfile -File $run Start @a | ConvertFrom-Json
if ($LASTEXITCODE -or !$launch.mo2ProcessId) { throw 'Check launch' }
$b = $a + @('-Mo2ProcessId', $launch.mo2ProcessId)
$first = powershell.exe -NoProfile -File $run Probe @b | ConvertFrom-Json
```

`Probe`가 대기 중이면 그 명령만 반복한다. 이번 실행의 `connected`와 `gameStamp`가 확인돼야 조작할 수 있다. 잠금 만료 전에 `renew -Id`로 연장한다. 차례를 받았다면 그보다 먼저 `pcq.py renew <표 번호> --minutes 30`으로 차례를 늘린다. 운영 스크립트는 임의로 잠금을 획득하거나 해제하지 않는다.

```powershell
if ($first.status -ne 'connected' -or !$first.gameStamp) { throw 'Not connected' }
$c = $b + @('-ExpectedGame', $first.gameStamp)
powershell.exe -NoProfile -File $run Probe @c -Readiness
'{"action":"status"}' | powershell.exe -NoProfile -File $run Input @c -InputJson stdin
python scripts/check-bridge.py --profile $profileName --mo2 $launch.mo2ProcessId --game $first.gameStamp --lease $lease.lock.id
```

WSL에서 같은 작업의 값을 이어 쓸 때 `mo2_root`는 Windows 경로로 지정한다. 별도 세션의 잠금 값은 사용하지 않는다.

```bash
run="$(wslpath -w "$(realpath scripts/session.ps1)")"
printf '%s\n' '{"action":"status"}' | powershell.exe -NoProfile -File "$run" Input \
  -Root "${mo2_root:?}" -Profile "${profile:?}" -LockId "${lease_id:?}" \
  -Mo2ProcessId "${mo_pid:?}" -ExpectedGame "${stamp:?}" -InputJson stdin
```

## 입력 동작

v1.1.0부터 `capabilities`의 `version`은 SPS Controls 버전이고 `runtime`은 게임 버전이다. `readiness`에 준비 지연 사유가 표시된다. `Probe -Readiness`에서도 `controlsRuntime`과 `controlsReadiness`를 볼 수 있다. 목록 밖의 게임에서는 도구 등록을 생략하며 `SPSControls.log`에 감지한 버전을 남긴다.

MCP의 `sps_input`을 먼저 찾는다. 연결 전에 읽어 둔 도구 목록에 없으면 위의 `Input` 경로를 사용한다. 로딩과 팝업을 확인하고 `capabilities`에서 `contract=1`, 현재 게임과 같은 PID, `ready=true`, `busy=false`를 확인한다. 상태 조회로 현재 창 크기와 남은 입력을 읽는다. 두 도구에서 같은 동작을 중복 전송하지 않는다.

| 목적 | 인자 예시 |
|---|---|
| 상태 | `{"action":"status"}` |
| 카메라 회전 | `{"action":"look","dx":150,"dy":-60,"durationMs":200}` |
| 휠 | `{"action":"wheel","steps":-3,"intervalMs":120}` |
| 커서 이동 | `{"action":"move","x":480,"y":360}` |
| 현재 위치 클릭 | `{"action":"click","button":"left"}` |
| 드래그 | `{"action":"drag","x":80,"y":120,"toX":360,"toY":180,"durationMs":300}` |
| 키 입력 | `{"action":"tap","key":"tab"}` |
| 길게 누르기 | `{"action":"down","key":"w","owner":"trial","maxHoldMs":2000}` |
| 해제 | `{"action":"up","key":"w","owner":"trial"}` |
| 조합키 | `{"action":"chord","keys":["shift","w"],"durationMs":300}` |
| 이동하며 회전 | `{"action":"sequence","events":[{"action":"down","key":"w"},{"action":"look","dx":100,"durationMs":200},{"action":"up","key":"w"}]}` |

- `look`은 커서 메뉴를 닫은 상태에서 보낸다. 상대 이동량은 각도와 다르며 감도·반전 설정의 영향을 받는다. `wheel`의 양수는 위, 음수는 아래다. 1~64칸을 지원한다.
- 절대 좌표는 `status.client`가 반환한 게임 창 크기에 맞춘다. 클릭하기 전에 강조된 메뉴 항목을 확인한다. 키 이름 또는 DIK 코드 1~255, `mouse1`~`mouse8` 또는 256~263을 사용할 수 있다.
- 동시에 6개까지 누를 수 있다. `down`의 기본 제한은 5초, 최대 15초다. 시퀀스는 누름과 해제를 맞춰야 하며 최대 64개 동작, 12초, 내부 256단계다. `wait`에는 `durationMs`를 준다.
- 호출이 시간 초과되면 게임 상태를 확인한다. `ok`와 `completed`는 입력 처리 결과다. 실제 메뉴 변화, `camera get`의 각도와 줌을 비교한다. `held=[]`를 확인하고 본인 시험의 입력이 남으면 `releaseAll`로 정리한다.

## 종료

이번에 시작한 게임의 소유권을 다시 확인한다. 저장 요청이 없으면 DevBench `console`로 `qqq`를 한 번 보내고 게임과 MO2의 종료를 확인한다. 시험용 변경을 복원하고 공용 도구에 기록한 변경이 있으면 원본 해시 확인 후에만 `-Restored`를 사용한다.

```powershell
powershell.exe -NoProfile -File $lock release -Id $lease.lock.id
# 차례를 받았다면: python "$HOME\.claude\skills\pc-queue\scripts\pcq.py" release <표 번호>
powershell.exe -NoProfile -File $run Status
```
