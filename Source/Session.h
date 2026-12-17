#pragma once
// Local recovery files are separate from every manually saved document.
struct Session:project::Autosaver{
    using Path=project::Path;
    Path target,folder;
    HANDLE lock=INVALID_HANDLE_VALUE;
    bool enabled=false,held=false;
    ~Session(){settleWriter();if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);}
    bool owns()const{return lock!=INVALID_HANDLE_VALUE;}
    bool pending()const{return ui.projectDirty||ui.d.dirty();}
    void badge(const Str& msg,bool warn=false){ui.recoveryInfo=msg;ui.recoveryAlert=warn;if(window)InvalidateRect(window,nullptr,FALSE);}
    void changed(){
        touch(GetTickCount64());ui.projectDirty=true;
        if(enabled&&!io.joinable())badge(L"자동 저장 대기");
    }
    void settle(){
        if(!io.joinable())return;
        settleWriter();
        if(ok){
            badge(revision==checkpoint?L"복구본 저장됨":L"자동 저장 대기");
        }else{
            badge(L"자동 저장 실패",true);
            ui.status=L"복구본을 만들지 못했습니다. 디스크 공간을 확인하고 프로젝트를 직접 저장하세요.";
        }
    }
    void tick(){
        if(io.joinable()){if(done.load())settle();else return;}
        if(!enabled||!pending()||!IsWindowEnabled(window))return;
        try{
            if(begin(folder,ui,GetTickCount64()))badge(L"자동 저장 중");
        }catch(...){badge(L"자동 저장 실패",true);}
    }
    void clean(){
        settle();
        if(!owns()||held)return;
        for(int i=0;i<2;i++){
            std::error_code ec;project::fs::remove(project::slot(folder,i),ec);
            if(ec){enabled=false;held=true;badge(L"복구본 보존",true);return;}
        }
        reset();
        badge(enabled?L"자동 저장 켬":L"자동 저장 끔",!enabled);
    }
    void newSource(){
        clean();target.clear();ui.projectName.clear();ui.projectDirty=false;
    }
    bool isRecovery(const Path& p)const{
        if(folder.empty())return false;
        std::error_code ec;
        return project::fs::equivalent(p.parent_path(),folder,ec);
    }
    void init()try{
        wchar_t base[4096]{};
        DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",base,4096);
        require(n&&n<4096,L"로컬 폴더 없음");
        folder=Path(base)/L"Nectra"/L"Prism"/L"Recovery";
        project::fs::create_directories(folder);
        lock=CreateFileW((folder/L"editor.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
            FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(!owns()){badge(L"자동 저장 잠김",true);return;}
        // Only discard interrupted, unpublished temp files in our private directory.
        for(auto& file:project::fs::directory_iterator(folder)){
            auto s=file.path().filename().wstring();
            for(auto tag:{L"Recovery-A.prism.tmp-",L"Recovery-B.prism.tmp-"}){
                auto size=std::wcslen(tag);
                if(s.size()>size&&s.compare(0,size,tag)==0&&s.find_first_not_of(L"0123456789",size)==Str::npos){
                    std::error_code ec;project::fs::remove(file.path(),ec);
                }
            }
        }
        held=project::hasBackup(folder);enabled=!held;
        badge(held?L"복구본 보존":L"자동 저장 켬",held);
    }catch(...){enabled=false;held=true;badge(L"자동 저장 불가",true);}
    Str ask(bool saving){
        wchar_t name[4096]{};
        if(saving){
            Str suggested=target.empty()?ui.title.substr(0,ui.title.find_last_of(L'.'))+L".prism":target.stem().wstring()+L"-2.prism";
            std::wcsncpy(name,suggested.c_str(),4095);
        }
        OPENFILENAMEW o{};o.lStructSize=sizeof o;o.hwndOwner=window;o.lpstrFile=name;o.nMaxFile=4096;
        o.lpstrFilter=L"Prism Project (*.prism)\0*.prism\0\0";o.lpstrDefExt=L"prism";
        o.lpstrTitle=saving?L"Prism 프로젝트 저장":L"Prism 프로젝트 열기";
        o.Flags=OFN_NOCHANGEDIR|OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|(saving?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(!(saving?GetSaveFileNameW(&o):GetOpenFileNameW(&o)))return {};
        require(!_wcsicmp(Path(name).extension().c_str(),L".prism"),L".prism 확장자를 사용하세요.");
        return name;
    }
    bool saveAs(bool copy){
        Path dest=target;
        if(copy||dest.empty()){dest=ask(true);if(dest.empty())return false;}
        require(!isRecovery(dest),L"자동 복구 폴더 밖에 저장하세요.");
        settle();
        SetCursor(LoadCursorW(nullptr,IDC_WAIT));project::save(dest,ui);
        target=dest;ui.projectName=dest.filename().wstring();
        ui.projectDirty=false;ui.d.markSaved();clean();
        ui.status=L"프로젝트 저장 완료   ·   "+ui.projectName;
        return true;
    }
    bool discard(){
        if(!pending())return true;
        int answer=MessageBoxW(window,L"프로젝트에 변경 사항을 저장할까요?\n예  ·  프로젝트 저장\n아니요  ·  변경 사항과 현재 자동 복구본 삭제\n취소  ·  편집 계속",appTitle,
            MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON1);
        return answer==IDNO||(answer==IDYES&&saveAs(false));
    }
    void open(const Path& path){
        if(path.empty())return;
        if(!discard())return;
        auto next=project::load(path);next.ui.refresh();
        bool standalone=!next.generation&&!isRecovery(path);
        newSource();ui=std::move(next.ui);
        if(standalone){target=path;ui.projectName=path.filename().wstring();}
        else changed();
        badge(enabled?L"자동 저장 켬":held?L"복구본 보존":L"자동 저장 끔",!enabled);
        ui.status=L"프로젝트 열기   ·   "+ui.title+L"   /   기록 "+num(ui.d.index)+L" / "+num(ui.d.history.size());
    }
    bool recover(){
        if(!owns()||!held)return false;
        int reply=MessageBoxW(window,L"이전 작업의 자동 복구본이 있습니다.\n예  ·  가장 최근의 정상 복구본 열기\n아니요  ·  복구본을 보존하고 자동 저장 보류\n취소  ·  복구본 삭제 여부 선택",appTitle,MB_YESNOCANCEL|MB_ICONQUESTION);
        if(reply==IDCANCEL){
            if(MessageBoxW(window,L"이전 복구본을 삭제하고 자동 저장을 켤까요?",appTitle,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES){
                held=false;enabled=true;clean();if(pending())changed();
            }
            return false;
        }
        if(reply!=IDYES||!discard())return false;
        bool fallback=false;auto next=project::latest(folder,fallback);
        next.ui.refresh();settle();target.clear();ui=std::move(next.ui);
        generation=next.generation;enabled=true;held=false;changed();checkpoint=revision;
        badge(L"복구됨");
        ui.status=fallback?L"정상인 이전 복구본을 열었습니다. 새 프로젝트로 저장하세요.":L"자동 복구 완료  ·  프로젝트 저장을 눌러 새 파일로 보관하세요.";
        return true;
    }
    void toggle(){
        if(!owns()){MessageBoxW(window,L"다른 편집기 창이 자동 저장을 사용 중이거나 로컬 폴더에 쓸 수 없습니다. 프로젝트를 직접 저장하세요.",appTitle,MB_OK);return;}
        if(held){recover();return;}
        if(enabled){
            if(MessageBoxW(window,L"이번 실행에서 자동 저장을 끄고 현재 복구본을 삭제할까요?",appTitle,MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            enabled=false;clean();
        }else{enabled=true;badge(L"자동 저장 켬");if(pending())changed();}
    }
} session;
