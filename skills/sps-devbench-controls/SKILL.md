---
name: sps-devbench-controls
description: Skyrim 게임 안에서 DevBench의 독립 sps_input 도구로 키보드·마우스·카메라·휠·드래그를 시험하고 실제 메뉴와 카메라 변화를 대조할 때 사용한다. Windows와 WSL에서 같은 MO2를 공유하는 Codex 및 Claude 세션에 적용한다.
---

# SPS Controls 사용 절차

1. 현재 작업의 게임 시험 권한과 MO2 프로필을 확인한다. 공용 잠금을 먼저 확보한다. 다른 사용자나 세션이 시작한 게임은 조작하지 않는다. 잠금 만료 또는 인스턴스 변경 시 입력을 중단한다.
2. 저장소의 `scripts/session.ps1`으로 이번 실행의 프로필, MO2 PID, 게임 시작 시각과 PID, 리스너를 검증한다. `Probe -Readiness`에서 로딩·팝업과 `controlsReady`를 확인한다. v1.1.0부터 `controlsRuntime`과 `controlsReadiness`로 게임 버전과 입력 준비 상태를 확인한다. 공유 환경에서는 기존 공용 잠금 도구를 그대로 사용한다.
3. MCP의 `sps_input`에서 `capabilities`와 `status`를 읽는다. 계약 버전 1, 일치하는 PID, `ready=true`, `busy=false`와 남은 입력을 확인한다. 기본 `input`의 준비 상태는 별도다. 목록에 도구가 없으면 검증한 같은 세션의 `session.ps1 Input`을 이용한다. 시간 초과가 난 동작은 상태를 확인하기 전까지 재전송하지 않는다.
4. `look`에는 상대 이동량을, `move`에는 현재 게임 창 클라이언트 픽셀을 보낸다. `wheel`은 양수가 위, 음수가 아래다. 클릭 전 실제 메뉴의 강조 상태를 확인한다. 입력 뒤 카메라 각도·줌, 메뉴 전환, 스크롤 값 등을 읽는다. 성공 응답만으로 동작을 판정하지 않는다.
5. `down`과 `up`은 같은 소유자와 도구로 짝지어 보낸다. 끝나면 `held=[]`를 확인한다. 본인 시험의 입력을 해제한 뒤 직접 시작한 게임만 저장 없이 종료한다. MO2와 게임이 종료되고 시험용 변경이 복구된 뒤에 공용 잠금을 해제한다.

전체 명령과 예시는 이 저장소의 `docs/usage.md`에 있다. 게임 실행 검증, 기록 재검사, 빌드 결과를 각각 보고한다.
