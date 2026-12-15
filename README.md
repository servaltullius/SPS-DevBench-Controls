# SPS DevBench Controls

Skyrim SE·AE에서 DevBench에 `sps_input`을 등록하는 독립 SKSE 플러그인이다. 게임 안에서 키보드, 마우스, 휠, 시점 회전, 드래그와 연속 입력을 보낸다. DevBench가 제공하는 API 001을 사용하며 별도 네트워크 서버를 열지 않는다.

**[v1.1.0 프리릴리스 설치 ZIP](https://github.com/servaltullius/SPS-DevBench-Controls/releases/download/v1.1.0/SPSControls-1.1.0-candidate.zip)**은 Windows x64용 `SPSControls.dll` 하나로 아래 14개 런타임을 대상으로 한다. 14개 모두 오프라인 검사를 통과했다. 이 빌드의 실게임 입력은 아직 확인하지 않았다.

1.6.1170에서 실게임 검증을 마친 버전이 필요하면 [v1.0.0 정식 설치 ZIP](https://github.com/servaltullius/SPS-DevBench-Controls/releases/download/v1.0.0/SPSControls-1.0.0-verified.zip)을 사용한다. MO2에서는 두 버전 중 하나만 활성화한다.

| 구분 | SkyrimSE.exe 버전 |
|---|---|
| Steam SE | 1.5.97 |
| Steam AE 1.6 | 1.6.317, 1.6.318, 1.6.323, 1.6.342, 1.6.353, 1.6.629, 1.6.640, 1.6.1130, 1.6.1170 |
| GOG | 1.6.659, 1.6.1179 |
| Steam AE 1.7 | 1.7.99, 1.7.104 |

[버전별 검사 범위](docs/validation.md) · [조작과 MCP 확인](docs/usage.md) · [소스 및 라이선스](NOTICE.md)

## 설치

1. 게임 실행 파일 버전에 맞는 SKSE와 Address Library를 설치한다. 해당 게임에서 API 001을 제공하는 공식 DevBench가 정상 로드되어야 한다. 1.7 계열에는 해당 버전의 새 형식 Address Library가 필요하다.
2. MO2에서 설치 ZIP을 **SPS Controls - DevBench Input**이라는 별도 모드로 설치한다. 필요한 프로필에서 DevBench와 함께 활성화한다. 공용 MO2에서는 먼저 해당 인스턴스의 공용 잠금을 확보한다.
3. SKSE로 시작하고 `SPSControls.log`에서 `registered sps_input`, `first input poll, ready`를 확인한다. MCP의 `sps_input`에서 `{"action":"capabilities"}`를 호출해 준비 상태를 읽는다.

DevBench 업데이트 시에는 공식 모드와 브리지를 같은 배포본으로 교체하고 이 모드를 유지한다. 이전 DevBench 수정 패치는 [과거 기록](legacy/README.md)에만 남아 있다. 게임 런타임이나 API가 변경되면 다시 시험한다.

## 소스 빌드

Windows x64에서 Git, Visual Studio C++ x64 도구, Windows SDK가 필요하다. 시험 환경은 Visual Studio 2026과 SDK 10.0.26100.0이다. 기록 검사는 Python 3.10 이상으로 실행한다. GitHub가 자동으로 만든 소스 ZIP에는 Git 서브모듈 정보가 빠지므로 Git으로 복제한다.

```powershell
git clone --recurse-submodules --shallow-submodules https://github.com/servaltullius/SPS-DevBench-Controls.git
Set-Location SPS-DevBench-Controls
.\build.ps1
python tests/check_release.py
python tests/check_run.py
.\scripts\package.ps1
```

- `build.ps1`은 체크아웃되지 않은 서브모듈을 초기화하고 CommonLib와 OpenVR 리비전을 확인한다. SHA-256을 대조한 xmake 3.1.3을 출력 루트의 `.tools`에서 사용한다. 첫 빌드에는 인터넷 연결이 필요하다. PowerShell 7에서 실행하는 것을 권장한다.
- `xmake-requires.lock`으로 패키지 버전을 고정했다. CommonLib는 소스에서 빌드한다. `-Jobs`, `-SdkVersion`, `-VsPath`를 지정할 수 있다. 빌드 환경을 바꿨다면 `-Rebuild`로 플러그인과 의존성을 다시 컴파일한다. 선택 인자 `-AddressLibrary`에 14개 버전의 실제 주소 파일이 있는 폴더를 주면 주소 검사까지 실행한다. 빌드는 MO2를 변경하지 않는다.
- `G:/skyrim-build`가 있으면 출력 루트는 `G:/skyrim-build/SPS-DevBench-Controls`이고, 없으면 프로젝트 루트다. 이 경로를 기준으로 빌드 결과는 `build/windows/x64/releasedbg/SPSControls.dll`이고 설치용 ZIP은 `dist/`에 생긴다. 원래 게임에서 검증한 DLL과 일치하는 경우에만 파일명에 `verified`가 붙는다.
- 복원하려면 릴리스 ZIP을 받아 `python tests/check_release.py --artifact <ZIP 경로>`로 확인한다. 원본 DLL과 같은 SHA-256이 필요한 경우 릴리스 파일을 사용한다. 재빌드한 DLL은 컴파일 환경과 디버그 정보에 따라 해시가 달라질 수 있다.

## 디렉터리

| 위치 | 내용 |
|---|---|
| [src](src) | SKSE 플러그인, 런타임 목록과 DevBench API |
| [tests](tests) | 입력 계획, 런타임 호환성, 익명화한 게임 관측값의 회귀 검사 |
| [scripts](scripts) | 패키지 생성, 설치, 소유한 게임 확인, MCP 점검 |
| [skills](skills/sps-devbench-controls/SKILL.md) | Windows·WSL에서 Codex와 Claude가 공유할 조작 지침 |
| [docs](docs) | 검증한 파일 해시, 설치와 동작 확인 방법 |

## 제한

실제 게임 입력 큐를 쓰므로 모드별 키 매핑, 카메라 감도와 메뉴 상태의 영향을 받는다. OS 커서 조작, 별도 오버레이 입력, 게임패드, VR, LE, Epic, Microsoft Store·Game Pass는 지원 범위 밖이다. 목록에 없는 런타임이나 예상과 다른 키보드 장치에서는 입력 경로를 설치하지 않는다.
