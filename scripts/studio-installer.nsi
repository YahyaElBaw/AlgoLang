Unicode True
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!ifndef VERSION
  !define VERSION "1.1.3"
!endif
!ifndef SRC_ROOT
  !define SRC_ROOT ".."
!endif
!ifndef OUT_FILE
  !define OUT_FILE "${SRC_ROOT}\docs\downloads\AlgoLang-Studio-Setup.exe"
!endif

Name "AlgoLang Studio ${VERSION}"
OutFile "${OUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\Algo"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "InstallDir"
Icon "${SRC_ROOT}\icons\algo.ico"
UninstallIcon "${SRC_ROOT}\icons\algo.ico"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ABORTWARNING
!define MUI_ICON "${SRC_ROOT}\icons\algo.ico"
!define MUI_UNICON "${SRC_ROOT}\icons\algo.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\studio\algolang-studio.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Lancer AlgoLang Studio maintenant"

Var DialogProjects
Var ProjectsDirEdit
Var BrowseBtn
Var ProjectsDirPath

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
Page custom ProjectsPageCreate ProjectsPageLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "French"

Function ProjectsPageCreate
  StrCmp $ProjectsDirPath "" 0 +2
    StrCpy $ProjectsDirPath "$DOCUMENTS\AlgoLang"

  !insertmacro MUI_HEADER_TEXT "Dossier des projets .algo" "Choisissez le dossier par défaut pour enregistrer vos algorithmes (Enregistrer sous / F5)."
  nsDialogs::Create 1018
  Pop $DialogProjects
  ${If} $DialogProjects == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 0 100% 24u "Lorsque vous exécutez (F5) un fichier non enregistré dans AlgoLang Studio, l'assistant « Enregistrer sous » s'ouvrira dans ce dossier :"
  Pop $0

  ${NSD_CreateText} 0 30u 78% 14u "$ProjectsDirPath"
  Pop $ProjectsDirEdit

  ${NSD_CreateButton} 80% 29u 20% 15u "Parcourir..."
  Pop $BrowseBtn
  ${NSD_OnClick} $BrowseBtn OnBrowseProjectsDir

  ${NSD_CreateLabel} 0 56u 100% 34u "Remarque : la compilation native (Ctrl+B) et « algo run » utilisent LLVM 18+ (MSYS2 UCRT64). Vous pourrez modifier ce dossier à tout moment dans Paramètres."
  Pop $0

  nsDialogs::Show
FunctionEnd

Function OnBrowseProjectsDir
  ${NSD_GetText} $ProjectsDirEdit $ProjectsDirPath
  nsDialogs::SelectFolderDialog "Sélectionner le dossier racine de vos fichiers .algo" "$ProjectsDirPath"
  Pop $0
  ${If} $0 != "error"
    StrCpy $ProjectsDirPath $0
    ${NSD_SetText} $ProjectsDirEdit "$ProjectsDirPath"
  ${EndIf}
FunctionEnd

Function ProjectsPageLeave
  ${NSD_GetText} $ProjectsDirEdit $ProjectsDirPath
  ${If} $ProjectsDirPath == ""
    StrCpy $ProjectsDirPath "$DOCUMENTS\AlgoLang"
  ${EndIf}
FunctionEnd

Section "AlgoLang Studio & CLI" SecMain
  ; Close running Studio / compiler binaries cleanly so upgrades overwrite all files
  nsExec::Exec 'taskkill /F /IM algolang-studio.exe /T'
  nsExec::Exec 'taskkill /F /IM algoc.exe /T'
  nsExec::Exec 'taskkill /F /IM algo.exe /T'

  SetOutPath "$INSTDIR\bin"
  File "/oname=algo.exe" "${SRC_ROOT}\ide\src-tauri\binaries\algo-x86_64-pc-windows-gnu.exe"
  File "/oname=algoc.exe" "${SRC_ROOT}\ide\src-tauri\binaries\algoc-x86_64-pc-windows-gnu.exe"

  SetOutPath "$INSTDIR\lib"
  File "${SRC_ROOT}\ide\src-tauri\binaries\libalgort.a"

  SetOutPath "$INSTDIR\share\icons"
  File "${SRC_ROOT}\icons\algo.ico"

  SetOutPath "$INSTDIR\studio"
  File "${SRC_ROOT}\ide\src-tauri\target\release\algolang-studio.exe"
  File "${SRC_ROOT}\ide\src-tauri\target\release\WebView2Loader.dll"
  File "${SRC_ROOT}\icons\algo.ico"
  File "/oname=algo.exe" "${SRC_ROOT}\ide\src-tauri\binaries\algo-x86_64-pc-windows-gnu.exe"
  File "/oname=algoc.exe" "${SRC_ROOT}\ide\src-tauri\binaries\algoc-x86_64-pc-windows-gnu.exe"

  SetOutPath "$INSTDIR\studio\binaries"
  File "${SRC_ROOT}\ide\src-tauri\binaries\libalgort.a"

  ; Ensure default .algo projects folder exists
  CreateDirectory "$ProjectsDirPath"

  ; Write AlgoLang Studio settings.json so Save-As (F5) defaults to $ProjectsDirPath
  CreateDirectory "$APPDATA\org.algolang.studio"
  IfFileExists "$APPDATA\org.algolang.studio\settings.json" SkipSettings WriteSettings
  WriteSettings:
    FileOpen $1 "$APPDATA\org.algolang.studio\settings.json" w
    ; Escape backslashes in JSON via PowerShell helper right after install or write clean forward slashes
    FileClose $1
    ExecWait 'powershell -NoProfile -ExecutionPolicy Bypass -Command "$$p = [Environment]::GetFolderPath(\"ApplicationData\") + \"\\org.algolang.studio\\settings.json\"; $$obj = [PSCustomObject]@{ defaultProjectsDir = \"$ProjectsDirPath\"; theme = \"system\"; fontSize = 14; autoSave = $$false; autoReplaceArrows = $$true; optLevel = \"O2\"; setupCompleted = $$true }; [IO.File]::WriteAllText($$p, ($$obj | ConvertTo-Json -Depth 4), (New-Object System.Text.UTF8Encoding($$false)))"'
  SkipSettings:

  ; Add bin (and MSYS2 ucrt64\bin if present) to User PATH
  ExecWait 'powershell -NoProfile -ExecutionPolicy Bypass -Command "$$bin = \"$INSTDIR\\bin\"; $$cur = [Environment]::GetEnvironmentVariable(\"Path\", \"User\"); $$parts = @(($$cur -split \";\") | Where-Object { $$_ -and $$_.Trim() -ne \"\" }); if ($$parts -notcontains $$bin) { $$parts += $$bin }; if ((Test-Path \"C:\\msys64\\ucrt64\\bin\") -and ($$parts -notcontains \"C:\\msys64\\ucrt64\\bin\")) { $$parts += \"C:\\msys64\\ucrt64\\bin\" }; [Environment]::SetEnvironmentVariable(\"Path\", ($$parts -join \";\"), \"User\")"'

  ; Register .algo file association + AL Explorer icon + Open in AlgoLang Studio
  WriteRegStr HKCU "Software\Classes\.algo" "" "Algo.SourceFile"
  WriteRegStr HKCU "Software\Classes\.algo" "Content Type" "text/plain"
  WriteRegStr HKCU "Software\Classes\.algo" "PerceivedType" "text"
  WriteRegStr HKCU "Software\Classes\.algo\OpenWithProgids" "Algo.SourceFile" ""
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile" "" "Algo Source File"
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\DefaultIcon" "" '"$INSTDIR\share\icons\algo.ico",0'
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\shell\open" "" "Ouvrir dans AlgoLang Studio"
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\shell\open\icon" "" '"$INSTDIR\share\icons\algo.ico",0'
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\shell\open\command" "" '"$INSTDIR\studio\algolang-studio.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\shell\run" "" "Exécuter avec Algo"
  WriteRegStr HKCU "Software\Classes\Algo.SourceFile\shell\run\command" "" 'cmd.exe /k "chcp 65001 >nul && "$INSTDIR\bin\algo.exe" run "%1""'
  WriteRegStr HKCU "Software\Classes\Applications\algolang-studio.exe\DefaultIcon" "" '"$INSTDIR\share\icons\algo.ico",0'

  ; Shortcuts (use $INSTDIR\studio as Start In directory)
  SetOutPath "$INSTDIR\studio"
  CreateDirectory "$SMPROGRAMS\AlgoLang Studio"
  CreateShortcut "$SMPROGRAMS\AlgoLang Studio\AlgoLang Studio.lnk" "$INSTDIR\studio\algolang-studio.exe" "" "$INSTDIR\share\icons\algo.ico" 0
  CreateShortcut "$SMPROGRAMS\AlgoLang Studio\Désinstaller AlgoLang Studio.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\share\icons\algo.ico" 0
  CreateShortcut "$DESKTOP\AlgoLang Studio.lnk" "$INSTDIR\studio\algolang-studio.exe" "" "$INSTDIR\share\icons\algo.ico" 0

  ; Refresh Windows Explorer icon cache immediately
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0x0000, p 0, p 0)'
  ExecWait 'ie4uinit.exe -show'

  ; Uninstaller + Add/Remove Programs metadata
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "DisplayName" "AlgoLang Studio ${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "DisplayIcon" "$INSTDIR\share\icons\algo.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "Publisher" "AlgoLang"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio" "InstallDir" "$INSTDIR"
SectionEnd

Section "Uninstall"
  RMDir /r "$INSTDIR\studio"
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"

  RMDir /r "$SMPROGRAMS\AlgoLang Studio"
  Delete "$DESKTOP\AlgoLang Studio.lnk"

  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AlgoLangStudio"
  DeleteRegKey HKCU "Software\Classes\.algo"
  DeleteRegKey HKCU "Software\Classes\Algo.SourceFile"
SectionEnd
