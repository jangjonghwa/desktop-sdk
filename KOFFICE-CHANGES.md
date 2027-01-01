# K-Office 데스크톱 수정 내역 (desktop-sdk)

바탕: [ONLYOFFICE desktop-sdk](https://github.com/ONLYOFFICE/desktop-sdk) v10.0.0.169 (커밋 `a75c3532`, GNU AGPL v3)

이름, 로고, 아이콘 변경은 [desktop-apps의 수정 내역](https://github.com/jangjonghwa/desktop-apps/blob/koffice/KOFFICE-CHANGES.md)에 있습니다.

## ONLYOFFICE와 다른 점

### 문서 암복호화 (윈도우만)

코드는 [ChromiumBasedEditors/lib/src/protect](ChromiumBasedEditors/lib/src/protect)에 있습니다.

- **열기·저장:** 암호화된 문서는 서버에서 복호화해 열고, 저장하거나 내보낼 때 서버에서 암호화합니다. 실패하면 작업을 멈추고 원래 파일을 그대로 둡니다.
- **로그인:** 로그인이 필요하면 로그인 창을 띄웁니다.
- **암호화된 문서의 저장 형식:** 원래 형식과 PDF로만 저장하고 내보낼 수 있습니다. doc·xls·ppt는 docx·xlsx·pptx로도 저장할 수 있습니다.
- **그림과 웹 페이지:** 암호화할 수 없는 그림 형식과, 편집 화면이 직접 만드는 내려받기(HTML, 그림으로 저장)는 막습니다.
- **열 수 없는 형식:** 암호화된 PDF와 odt·ods·odp 등은 열지 않습니다.
- **설정:** `ascdocumentscore.dll` 옆의 `protect.ini`에서 읽습니다. 양식은 [protect.ini.example](ChromiumBasedEditors/lib/src/protect/protect.ini.example)입니다. 이 파일이 없으면 문서를 저장할 수 없습니다.

플러그인이 직접 쓰는 파일은 암호화하지 않습니다.

### 맞춤법 검사

한글이 든 단어는 문서에 지정된 언어와 상관없이 한국어 사전으로 검사합니다.

## 빌드

`koffice` 브랜치에 푸시하면 GitHub의 [Windows](.github/workflows/windows.yml) 작업이 `ascdocumentscore.dll`, `editors.exe`, `DesktopEditors.exe`를 윈도우 x64용으로 빌드합니다. 나머지 파일은 같은 버전의 ONLYOFFICE Desktop Editors 공식 배포판을 그대로 씁니다. desktop-apps는 그 저장소의 `koffice` 브랜치를 받아 함께 빌드합니다.

빌드 결과에는 `protect.ini`가 없습니다. 실제 서버 주소가 든 `protect.ini`와 그것을 넣은 설치 파일은 저장소나 릴리스에 올리지 마세요. 문서만 바꿀 때는 커밋 메시지에 `[skip ci]`를 넣으면 빌드하지 않습니다.

## 버전

버전은 K-Office 데스크톱 윈도우용 설치 파일의 번호입니다.

| 버전 | 날짜 | 커밋 | 바뀐 것 |
|---|---|---|---|
| 1.0.5 | 2027-01-01 | `814153dd` | 로그인 창의 입력 칸 이름을 "아이디"로 바꿈 |
| 1.0.4 | 2027-01-01 | `77923437` | 암호화된 문서는 원래 형식과 PDF로만 저장. 암호화되지 않던 HTML 내려받기와 "그림으로 저장"을 막음 |
| 1.0.3 | 2026-12-31 | `93ad8a24` | 한글 단어를 항상 한국어 사전으로 검사 |
| 1.0.2 | 2026-12-31 | `c6bab20f` | K-Office 로고와 아이콘 |
| 1.0.1 | 2026-12-31 | `8607abf8` | 일부 문서가 열리지 않던 것과 로그인 창에서 커서가 사라지던 것을 고침 |
| 1.0.0 | 2026-12-31 | `7663ce43` | 첫 빌드. 문서 암복호화, 윈도우 빌드 |

1.0.5는 Wine에서 설치, 로그인, 암호화된 docx·xlsx·pptx 열기와 저장, 저장 형식 제한을 확인했습니다. 실제 윈도우에서는 아직 확인하지 않았습니다.
