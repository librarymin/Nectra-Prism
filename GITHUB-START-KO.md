# GitHub 등록 준비 (RC1)

1. 이 ZIP은 GitHub 등록용 소스 스테이징입니다. MIT 고지가 반영된 별도 Full-Win64-KO-MIT ZIP은 Release asset으로 별도 보관합니다. 비교 DLL은 원래 Full ZIP의 Diagnostics에서 복사하면 됩니다.
2. 프로젝트 LICENSE는 MIT로 확정했습니다. 외부 의존성 및 합성 예제/학습 데이터의 공개 권리는 별도로 확인합니다. 기존 의존성 라이선스는 유지했습니다.
3. 사용자 PC의 Codex 또는 터미널에서 압축을 풀고 GitHub CLI 인증 상태를 확인하세요. 로그인 정보는 채팅에 입력하지 않습니다. 대상 계정이 librarymin인지 확인합니다.
4. 저장소 이름 Nectra-Prism, 공개 여부 Public(사용자 요청), 최초 Release v1.0.0-rc1(prerelease). 실제 DAW/마이크 검증 미완료를 README와 Release에 유지하세요.
5. 외부 구성 요소 공개 권리를 확인한 뒤, 소스 폴더에서 `git init -b main`, `git add .`, `git commit -m "Initial release candidate"`, `gh repo create librarymin/Nectra-Prism --public --source=. --remote=origin --push` (기존 저장소가 없는 경우). 이미 존재하면 덮어쓰지 말고 확인합니다.
6. MIT 고지가 반영된 Full ZIP을 Release의 첨부 파일로 등록: `gh release create v1.0.0-rc1 "<Full ZIP 경로>" --repo librarymin/Nectra-Prism --prerelease --title "Nectra Prism 1.0 RC1" --notes-file CHANGELOG.md` (이미 릴리스가 없다면). 배포 파일은 미서명 상태와 검증 한계를 명시합니다.

이 안내는 실행 전 수동 확인이 필요하며 자동 공개 스크립트가 아닙니다.
