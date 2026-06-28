/*
 * Win32 GUI Controls Designer  —  with RC Load/Save
 * Compile: gcc -o designer.exe main.c -lgdi32 -lcomctl32 -lcomdlg32 -mwindows
 * Version: gcc.exe (MinGW-W64 x86_64-ucrt-posix-seh, built by Brecht Sanders, r3) 16.1.0
 *
 * Save/Load format: Visual Studio-compatible .rc resource script (dialog units).
 */

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <commdlg.h>

/* ─── Constants ─────────────────────────────────────────────────────────── */
#define APP_NAME       L"Win32 GUI Designer"
#define TOOLBOX_W      170
#define PROPS_W        270
#define SPLITTER_W     5
#define HANDLE_SIZE    7
#define MAX_CONTROLS   512
#define MAX_SYMBOLS    512

#define IDC_TOOLBOX    1001
#define IDC_CANVAS     1002
#define IDC_PROPS      1003
#define IDC_GENCODE    1004
#define IDC_HELPBTN    1005

/* Help editor child IDs */
#define IDC_HELPEDIT   4001
#define IDC_HELPSAVE   4002
#define IDC_HELPCLOSE  4003
#define IDC_HELPSTATUS 4004

/* Property edit control IDs */
#define IDP_DLGID      1900
#define IDP_DLGCAP     1901
#define IDP_ID         2001
#define IDP_CAPTION    2002
#define IDP_X          2003
#define IDP_Y          2004
#define IDP_W          2005
#define IDP_H          2006
#define IDP_ENABLED    2008
#define IDP_VISIBLE    2009
#define IDP_TABSTOP    2010

/* Menu IDs */
#define IDM_FILE_NEW    3001
#define IDM_FILE_OPEN   3002
#define IDM_FILE_SAVE   3003
#define IDM_FILE_SAVEAS 3004
#define IDM_FILE_EXIT   3005

/* Drag states */
#define DRAG_NONE        0
#define DRAG_FROM_TOOL   1
#define DRAG_MOVE        2
#define DRAG_RESIZE      3
#define DRAG_CANVAS_RES  4

/* Resize handle indices */
#define H_NW 0
#define H_N  1
#define H_NE 2
#define H_E  3
#define H_SE 4
#define H_S  5
#define H_SW 6
#define H_W  7

/*
 * DLU <-> pixel conversion (8pt MS Shell Dlg @ 96 DPI baseline).
 * Visual Studio RC files store everything in dialog units.
 *   BaseUnitX = 6  (pixels per 4 horizontal DLUs)
 *   BaseUnitY = 13 (pixels per 8 vertical DLUs)
 */
#define DLU_BX 6
#define DLU_BY 13
static int px_to_dlux(int px)  { return (px * 4 + DLU_BX/2) / DLU_BX; }
static int px_to_dluy(int py)  { return (py * 8 + DLU_BY/2) / DLU_BY; }
static int dlux_to_px(int dlu) { return (dlu * DLU_BX + 2)  / 4; }
static int dluy_to_px(int dlu) { return (dlu * DLU_BY + 4)  / 8; }

/* ─── Control types ──────────────────────────────────────────────────────── */
typedef enum {
    CT_BUTTON=0, CT_DEFBUTTON, CT_EDIT, CT_MULTILINE_EDIT,
    CT_LABEL,    CT_GROUPBOX,  CT_CHECKBOX, CT_RADIO,
    CT_LISTBOX,  CT_COMBOBOX,  CT_HSCROLL,  CT_VSCROLL,
    CT_PROGRESS, CT_TRACKBAR,  CT_SPIN,     CT_TABCTRL,
    CT_COUNT
} CtrlType;

static const wchar_t *CTRL_NAME[CT_COUNT] = {
    L"Button",        L"Default Button", L"Edit Box",      L"Multiline Edit",
    L"Label",         L"Group Box",      L"Check Box",     L"Radio Button",
    L"List Box",      L"Combo Box",      L"H-Scrollbar",   L"V-Scrollbar",
    L"Progress Bar",  L"Trackbar",       L"Spin Control",  L"Tab Control"
};
static const wchar_t *CTRL_CLASS[CT_COUNT] = {
    L"BUTTON",   L"BUTTON",   L"EDIT",     L"EDIT",
    L"STATIC",   L"BUTTON",   L"BUTTON",   L"BUTTON",
    L"LISTBOX",  L"COMBOBOX", L"SCROLLBAR",L"SCROLLBAR",
    L"msctls_progress32", L"msctls_trackbar32",
    L"msctls_updown32",   L"SysTabControl32"
};
static const int CTRL_DEF_W[CT_COUNT] = {
    100,100,120,180, 80,140, 90, 90,
    120,120,160, 18,160,160, 50,200
};
static const int CTRL_DEF_H[CT_COUNT] = {
     28, 28, 24, 80, 20, 60, 22, 22,
     80, 24, 18, 80, 20, 30, 24, 28
};

/* ─── Design control ─────────────────────────────────────────────────────── */
typedef struct {
    CtrlType type;
    char     id[64];
    char     caption[256];
    int      x, y, w, h;
    BOOL     enabled, visible, tabstop;
} DesignCtrl;

/* ─── Symbol table (for RC #define resolution) ───────────────────────────── */
typedef struct { char name[64]; int value; } Symbol;
static Symbol g_sym[MAX_SYMBOLS];
static int    g_nsym = 0;

static void sym_clear(void) { g_nsym = 0; }

static void sym_add(const char *name, int val) {
    for (int i = 0; i < g_nsym; i++)
        if (strcmp(g_sym[i].name, name) == 0) { g_sym[i].value = val; return; }
    if (g_nsym < MAX_SYMBOLS) {
        strncpy(g_sym[g_nsym].name, name, 63);
        g_sym[g_nsym].value = val;
        g_nsym++;
    }
}

static int sym_resolve(const char *tok) {
    if (!tok || !tok[0]) return 0;
    if (tok[0] == '-' || isdigit((unsigned char)tok[0])) return atoi(tok);
    /* Well-known Windows IDs */
    if (!strcmp(tok,"IDOK"))     return 1;
    if (!strcmp(tok,"IDCANCEL")) return 2;
    if (!strcmp(tok,"IDABORT"))  return 3;
    if (!strcmp(tok,"IDRETRY"))  return 4;
    if (!strcmp(tok,"IDIGNORE")) return 5;
    if (!strcmp(tok,"IDYES"))    return 6;
    if (!strcmp(tok,"IDNO"))     return 7;
    if (!strcmp(tok,"IDC_STATIC")) return -1;
    for (int i = 0; i < g_nsym; i++)
        if (!strcmp(g_sym[i].name, tok)) return g_sym[i].value;
    return 0;
}

/* ─── Global state ───────────────────────────────────────────────────────── */
static HWND g_hwndMain    = NULL;
static HWND g_hwndToolbox = NULL;
static HWND g_hwndCanvas  = NULL;
static HWND g_hwndProps   = NULL;

static DesignCtrl g_ctrl[MAX_CONTROLS];
static int        g_nCtrl   = 0;
static int        g_selIdx  = -1;

static int g_canvasW = 640;
static int g_canvasH = 480;

/* Dialog-level properties */
static char g_dlgId[64]      = "IDD_DIALOG1";
static char g_dlgCaption[256]= "My Dialog";

/* File tracking */
static wchar_t g_currentFile[MAX_PATH] = {0};
static BOOL    g_modified = FALSE;

/* Drag state */
static int   g_dragState   = DRAG_NONE;
static int   g_dragToolIdx = -1;
static int   g_dragCtrlIdx = -1;
static int   g_dragHandle  = -1;
static POINT g_dragStart;
static RECT  g_dragRect;
static POINT g_ghostPt;

/* Splitter drag */
static int g_splitDrag   = 0;
static int g_splitStartX = 0;
static int g_toolboxW    = TOOLBOX_W;
static int g_propsW      = PROPS_W;

/* Property edit handles */
static HWND hPropDlgId, hPropDlgCap;
static HWND hPropId, hPropCaption;
static HWND hPropX, hPropY, hPropW, hPropH;
static HWND hPropEnabled, hPropVisible, hPropTabstop;
static HWND hBtnGenCode;
static HWND hBtnHelp;
static BOOL g_propUpdating = FALSE;

/* Help editor */
static HWND g_hwndHelp = NULL;

/* ─── Forward declarations ───────────────────────────────────────────────── */
LRESULT CALLBACK MainWndProc  (HWND,UINT,WPARAM,LPARAM);
LRESULT CALLBACK CanvasWndProc(HWND,UINT,WPARAM,LPARAM);
LRESULT CALLBACK PropsWndProc (HWND,UINT,WPARAM,LPARAM);

static void Layout(void);
static void DrawCanvas(HDC,RECT*);
static void DrawControl(HDC,int,BOOL);
static void DrawHandle(HDC,int,int);
static void GetHandleRect(int,int,RECT*);
static int  HitTestHandle(int,POINT);
static int  HitTestControls(POINT);
static void SelectControl(int);
static void DeleteSelectedControl(void);
static void UpdatePropsFromCtrl(void);
static void UpdateCtrlFromProps(void);
static void UpdateDlgFromProps(void);
static void GenerateCode(void);
static void ShowHelpEditor(void);
static void SaveRC(const wchar_t *path);
static BOOL LoadRC(const wchar_t *path);
static void NewProject(void);
static void UpdateTitleBar(void);
static BOOL PromptSaveIfModified(void);
static BOOL CtrlContainsPoint(int,POINT);
static void MakeDefaultId(CtrlType,char*,int);
static void InvalidateCanvas(void);
static void SetModified(BOOL m);

/* ─── Helpers ────────────────────────────────────────────────────────────── */
static void InvalidateCanvas(void) { if(g_hwndCanvas) InvalidateRect(g_hwndCanvas,NULL,TRUE); }

static void SetModified(BOOL m) {
    g_modified = m;
    UpdateTitleBar();
}

static void UpdateTitleBar(void) {
    wchar_t buf[MAX_PATH+64];
    wchar_t file[MAX_PATH] = L"Untitled";
    if (g_currentFile[0]) {
        /* extract filename */
        const wchar_t *p = wcsrchr(g_currentFile, L'\\');
        wcscpy(file, p ? p+1 : g_currentFile);
    }
    swprintf(buf, MAX_PATH+64, L"%s%s — " APP_NAME,
             g_modified ? L"*" : L"", file);
    SetWindowTextW(g_hwndMain, buf);
}

static void MakeDefaultId(CtrlType t, char *out, int sz) {
    static int cnt[CT_COUNT] = {0};
    const char *pfx[] = {
        "BTN","DEFBTN","EDIT","MEDIT",
        "LBL","GRP","CHK","RAD",
        "LST","CMB","HSCR","VSCR",
        "PRG","TRK","SPN","TAB"
    };
    cnt[t]++;
    snprintf(out, sz, "IDC_%s%d", pfx[t], cnt[t]);
}

static BOOL CtrlContainsPoint(int idx, POINT pt) {
    DesignCtrl *c = &g_ctrl[idx];
    return (pt.x>=c->x && pt.x<c->x+c->w && pt.y>=c->y && pt.y<c->y+c->h);
}

static void GetHandleRect(int idx, int h, RECT *out) {
    DesignCtrl *c = &g_ctrl[idx];
    int cx=c->x,cy=c->y,cw=c->w,ch=c->h,hs=HANDLE_SIZE;
    int mx=cx+cw/2-hs/2, my=cy+ch/2-hs/2;
    switch(h){
        case H_NW: SetRect(out,cx-hs,cy-hs,cx,cy);          break;
        case H_N:  SetRect(out,mx,cy-hs,mx+hs,cy);          break;
        case H_NE: SetRect(out,cx+cw,cy-hs,cx+cw+hs,cy);    break;
        case H_E:  SetRect(out,cx+cw,my,cx+cw+hs,my+hs);    break;
        case H_SE: SetRect(out,cx+cw,cy+ch,cx+cw+hs,cy+ch+hs); break;
        case H_S:  SetRect(out,mx,cy+ch,mx+hs,cy+ch+hs);    break;
        case H_SW: SetRect(out,cx-hs,cy+ch,cx,cy+ch+hs);    break;
        case H_W:  SetRect(out,cx-hs,my,cx,my+hs);          break;
    }
}

static int HitTestHandle(int idx, POINT pt) {
    for(int h=0;h<8;h++){RECT r; GetHandleRect(idx,h,&r); if(PtInRect(&r,pt)) return h;}
    return -1;
}

static int HitTestControls(POINT pt) {
    for(int i=g_nCtrl-1;i>=0;i--) if(CtrlContainsPoint(i,pt)) return i;
    return -1;
}

static void SelectControl(int idx) {
    g_selIdx = idx;
    UpdatePropsFromCtrl();
    InvalidateCanvas();
}

static void DeleteSelectedControl(void) {
    if(g_selIdx<0||g_selIdx>=g_nCtrl) return;
    for(int i=g_selIdx;i<g_nCtrl-1;i++) g_ctrl[i]=g_ctrl[i+1];
    g_nCtrl--;
    g_selIdx=-1;
    UpdatePropsFromCtrl();
    InvalidateCanvas();
    SetModified(TRUE);
}

/* ─── Property panel ─────────────────────────────────────────────────────── */
static void UpdatePropsFromCtrl(void) {
    g_propUpdating = TRUE;

    /* Dialog fields always updated */
    SetWindowTextA(hPropDlgId,  g_dlgId);
    SetWindowTextA(hPropDlgCap, g_dlgCaption);

    if(g_selIdx<0||g_selIdx>=g_nCtrl){
        SetWindowTextA(hPropId,"");      SetWindowTextA(hPropCaption,"");
        SetWindowTextA(hPropX,"");       SetWindowTextA(hPropY,"");
        SetWindowTextA(hPropW,"");       SetWindowTextA(hPropH,"");
        SendMessage(hPropEnabled,BM_SETCHECK,BST_UNCHECKED,0);
        SendMessage(hPropVisible,BM_SETCHECK,BST_UNCHECKED,0);
        SendMessage(hPropTabstop,BM_SETCHECK,BST_UNCHECKED,0);
        EnableWindow(hPropId,FALSE);     EnableWindow(hPropCaption,FALSE);
        EnableWindow(hPropX,FALSE);      EnableWindow(hPropY,FALSE);
        EnableWindow(hPropW,FALSE);      EnableWindow(hPropH,FALSE);
        EnableWindow(hPropEnabled,FALSE);EnableWindow(hPropVisible,FALSE);
        EnableWindow(hPropTabstop,FALSE);
    } else {
        DesignCtrl *c = &g_ctrl[g_selIdx];
        char buf[32];
        EnableWindow(hPropId,TRUE);      EnableWindow(hPropCaption,TRUE);
        EnableWindow(hPropX,TRUE);       EnableWindow(hPropY,TRUE);
        EnableWindow(hPropW,TRUE);       EnableWindow(hPropH,TRUE);
        EnableWindow(hPropEnabled,TRUE); EnableWindow(hPropVisible,TRUE);
        EnableWindow(hPropTabstop,TRUE);
        SetWindowTextA(hPropId,     c->id);
        SetWindowTextA(hPropCaption,c->caption);
        sprintf(buf,"%d",c->x); SetWindowTextA(hPropX,buf);
        sprintf(buf,"%d",c->y); SetWindowTextA(hPropY,buf);
        sprintf(buf,"%d",c->w); SetWindowTextA(hPropW,buf);
        sprintf(buf,"%d",c->h); SetWindowTextA(hPropH,buf);
        SendMessage(hPropEnabled,BM_SETCHECK,c->enabled?BST_CHECKED:BST_UNCHECKED,0);
        SendMessage(hPropVisible, BM_SETCHECK,c->visible ?BST_CHECKED:BST_UNCHECKED,0);
        SendMessage(hPropTabstop, BM_SETCHECK,c->tabstop ?BST_CHECKED:BST_UNCHECKED,0);
    }
    g_propUpdating = FALSE;
}

static void UpdateCtrlFromProps(void) {
    if(g_propUpdating) return;
    if(g_selIdx<0||g_selIdx>=g_nCtrl) return;
    DesignCtrl *c = &g_ctrl[g_selIdx];
    char buf[256];
    GetWindowTextA(hPropId,     c->id,     sizeof(c->id));
    GetWindowTextA(hPropCaption,c->caption,sizeof(c->caption));
    GetWindowTextA(hPropX,buf,sizeof(buf)); c->x=atoi(buf);
    GetWindowTextA(hPropY,buf,sizeof(buf)); c->y=atoi(buf);
    GetWindowTextA(hPropW,buf,sizeof(buf)); c->w=max(4,atoi(buf));
    GetWindowTextA(hPropH,buf,sizeof(buf)); c->h=max(4,atoi(buf));
    c->enabled=(SendMessage(hPropEnabled,BM_GETCHECK,0,0)==BST_CHECKED);
    c->visible =(SendMessage(hPropVisible, BM_GETCHECK,0,0)==BST_CHECKED);
    c->tabstop =(SendMessage(hPropTabstop, BM_GETCHECK,0,0)==BST_CHECKED);
    SetModified(TRUE);
    InvalidateCanvas();
}

static void UpdateDlgFromProps(void) {
    if(g_propUpdating) return;
    GetWindowTextA(hPropDlgId,  g_dlgId,      sizeof(g_dlgId));
    GetWindowTextA(hPropDlgCap, g_dlgCaption,  sizeof(g_dlgCaption));
    SetModified(TRUE);
}

/* ─── New / open / save project ─────────────────────────────────────────── */
static void NewProject(void) {
    g_nCtrl  = 0;
    g_selIdx = -1;
    g_canvasW = 640;
    g_canvasH = 480;
    strcpy(g_dlgId,     "IDD_DIALOG1");
    strcpy(g_dlgCaption,"My Dialog");
    g_currentFile[0] = 0;
    sym_clear();
    SetModified(FALSE);
    UpdatePropsFromCtrl();
    InvalidateCanvas();
}

static BOOL PromptSaveIfModified(void) {
    if(!g_modified) return TRUE;
    wchar_t msg[MAX_PATH+128];
    wchar_t file[MAX_PATH] = L"Untitled";
    if(g_currentFile[0]){
        const wchar_t *p=wcsrchr(g_currentFile,L'\\');
        wcscpy(file, p?p+1:g_currentFile);
    }
    swprintf(msg,MAX_PATH+128,L"Save changes to \"%s\"?",file);
    int r=MessageBoxW(g_hwndMain,msg,L"Win32 GUI Designer",
                      MB_YESNOCANCEL|MB_ICONQUESTION);
    if(r==IDCANCEL) return FALSE;
    if(r==IDYES){
        if(g_currentFile[0]){
            SaveRC(g_currentFile);
        } else {
            /* trigger save-as */
            SendMessage(g_hwndMain,WM_COMMAND,IDM_FILE_SAVEAS,0);
        }
    }
    return TRUE;
}

/* ─── RC save ────────────────────────────────────────────────────────────── */
/*
 * RC style helpers.
 * We emit styles as numeric hex when they have extra flags; otherwise
 * as readable WS_* / BS_* / ES_* tokens for compatibility with VS.
 */
static void WriteRCCtrl(FILE *f, DesignCtrl *c) {
    /* Convert pixel coords to dialog units */
    int rx = px_to_dlux(c->x);
    int ry = px_to_dluy(c->y);
    int rw = px_to_dlux(c->w);
    int rh = px_to_dluy(c->h);

    /* Build optional WS_DISABLED suffix */
    char disStr[32] = "";
    if(!c->enabled) strcpy(disStr,"|WS_DISABLED");

    char tabStr[32] = "";
    if(c->tabstop) strcpy(tabStr,"|WS_TABSTOP");

    char visStr[32] = "";
    if(!c->visible) strcpy(visStr,"|NOT WS_VISIBLE");

    switch(c->type){
    case CT_BUTTON:
        fprintf(f,"    PUSHBUTTON      \"%s\",%s,%d,%d,%d,%d%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_DEFBUTTON:
        fprintf(f,"    DEFPUSHBUTTON   \"%s\",%s,%d,%d,%d,%d%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_EDIT:
        fprintf(f,"    EDITTEXT        %s,%d,%d,%d,%d,ES_AUTOHSCROLL%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_MULTILINE_EDIT:
        fprintf(f,"    EDITTEXT        %s,%d,%d,%d,%d,ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_LABEL:
        fprintf(f,"    LTEXT           \"%s\",%s,%d,%d,%d,%d%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_GROUPBOX:
        fprintf(f,"    GROUPBOX        \"%s\",%s,%d,%d,%d,%d%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_CHECKBOX:
        fprintf(f,"    CHECKBOX        \"%s\",%s,%d,%d,%d,%d,BS_AUTOCHECKBOX%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_RADIO:
        fprintf(f,"    RADIOBUTTON     \"%s\",%s,%d,%d,%d,%d,BS_AUTORADIOBUTTON%s%s%s\n",
            c->caption,c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_LISTBOX:
        fprintf(f,"    LISTBOX         %s,%d,%d,%d,%d,LBS_STANDARD|LBS_NOINTEGRALHEIGHT%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_COMBOBOX:
        fprintf(f,"    COMBOBOX        %s,%d,%d,%d,%d,CBS_DROPDOWNLIST|WS_VSCROLL%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_HSCROLL:
        fprintf(f,"    SCROLLBAR       %s,%d,%d,%d,%d,SBS_HORZ%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_VSCROLL:
        fprintf(f,"    SCROLLBAR       %s,%d,%d,%d,%d,SBS_VERT%s%s%s\n",
            c->id,rx,ry,rw,rh,disStr,tabStr,visStr);
        break;
    case CT_PROGRESS:
        fprintf(f,"    CONTROL         \"\", %s,\"msctls_progress32\","
            "WS_CHILD|WS_VISIBLE%s,%d,%d,%d,%d\n",
            c->id,disStr,rx,ry,rw,rh);
        break;
    case CT_TRACKBAR:
        fprintf(f,"    CONTROL         \"\", %s,\"msctls_trackbar32\","
            "TBS_AUTOTICKS|WS_CHILD|WS_VISIBLE%s,%d,%d,%d,%d\n",
            c->id,disStr,rx,ry,rw,rh);
        break;
    case CT_SPIN:
        fprintf(f,"    CONTROL         \"\", %s,\"msctls_updown32\","
            "UDS_SETBUDDYINT|UDS_ALIGNRIGHT|WS_CHILD|WS_VISIBLE%s,%d,%d,%d,%d\n",
            c->id,disStr,rx,ry,rw,rh);
        break;
    case CT_TABCTRL:
        fprintf(f,"    CONTROL         \"%s\",%s,\"SysTabControl32\","
            "TCS_TABS|WS_CHILD|WS_VISIBLE%s,%d,%d,%d,%d\n",
            c->caption,c->id,disStr,rx,ry,rw,rh);
        break;
    default:
        break;
    }
}

static void SaveRC(const wchar_t *path) {
    char pathA[MAX_PATH];
    WideCharToMultiByte(CP_ACP,0,path,-1,pathA,MAX_PATH,NULL,NULL);
    FILE *f = fopen(pathA,"w");
    if(!f){
        MessageBoxW(g_hwndMain,L"Cannot open file for writing.",L"Error",MB_OK|MB_ICONERROR);
        return;
    }

    /* Header */
    fprintf(f,
        "// Win32 GUI Designer — Resource Script\n"
        "// Generated by Win32 GUI Designer\n"
        "// Compile your app:  gcc -o app.exe app.c app.rc.o -lgdi32 -lcomctl32 -mwindows\n"
        "//   windres app.rc -o app.rc.o\n"
        "//\n\n"
        "#include <windows.h>\n"
        "#include <commctrl.h>\n\n"
    );

    /* Emit #define for each control ID */
    fprintf(f,"// Control IDs\n");
    for(int i=0;i<g_nCtrl;i++){
        if(strcmp(g_ctrl[i].id,"IDC_STATIC")!=0)
            fprintf(f,"#define %-40s %d\n", g_ctrl[i].id, 1000+i);
    }
    fprintf(f,"\n");

    /* Dialog definition */
    int cxDlu = px_to_dlux(g_canvasW);
    int cyDlu = px_to_dluy(g_canvasH);

    fprintf(f,
        "%s DIALOGEX 0, 0, %d, %d\n"
        "STYLE DS_SETFONT | DS_MODALFRAME | DS_FIXEDSYS | WS_POPUP | WS_CAPTION | WS_SYSMENU\n"
        "CAPTION \"%s\"\n"
        "FONT 8, \"MS Shell Dlg\", 400, 0, 0x1\n"
        "BEGIN\n",
        g_dlgId, cxDlu, cyDlu, g_dlgCaption
    );

    for(int i=0;i<g_nCtrl;i++) WriteRCCtrl(f, &g_ctrl[i]);

    fprintf(f,"END\n");

    fclose(f);
    wcscpy(g_currentFile, path);
    SetModified(FALSE);
}

/* ─── RC load ────────────────────────────────────────────────────────────── */
/* Tiny tokenizer helpers */
static const char *sk(const char *p){
    while(*p==' '||*p=='\t') p++;
    return p;
}
static const char *rdtok(const char *p, char *buf, int sz){
    p=sk(p);
    int i=0;
    /* handle | as a token separator after first token */
    while(*p && *p!=',' && *p!=' ' && *p!='\t' && *p!='\r' && *p!='\n' && i<sz-1)
        buf[i++]=*p++;
    buf[i]=0;
    return p;
}
static const char *rdstr(const char *p, char *buf, int sz){
    p=sk(p);
    if(*p=='"'){
        p++;
        int i=0;
        while(*p && *p!='"' && i<sz-1){
            if(*p=='\\'&&*(p+1)) p++;
            buf[i++]=*p++;
        }
        if(*p=='"') p++;
        buf[i]=0;
        return p;
    }
    return rdtok(p,buf,sz);
}
static const char *skcomma(const char *p){
    p=sk(p); if(*p==',') p++;
    return p;
}
static const char *rdint(const char *p, int *val){
    char buf[48];
    p=sk(p);
    /* skip style flags (contains letters and |) — find the last comma-separated int cluster */
    p=rdtok(p,buf,sizeof(buf));
    /* If this token has '|' or letters, it's a style expression; skip past it */
    if(strchr(buf,'|')||(!buf[0]) ||
       (buf[0]!='-' && !isdigit((unsigned char)buf[0]))){
        /* style token — eat until we get a pure integer */
        /* keep skipping sub-tokens separated by | */
        while(*p=='|'){ p++; p=rdtok(p,buf,sizeof(buf)); }
        *val=0;
    } else {
        *val=atoi(buf);
    }
    return p;
}
/* Read an integer that may be preceded by style tokens followed by comma+int */
static const char *rdcoord(const char *p, int *val){
    p=sk(p);
    char buf[64];
    p=rdtok(p,buf,sizeof(buf));
    /* eat | sub-tokens (style flags) */
    while(*p=='|'){
        p++;
        char tmp[64];
        p=rdtok(p,tmp,sizeof(tmp));
    }
    /* Now we should be at a comma + the actual integer */
    if(*p==','){
        p++;
        p=rdtok(p,buf,sizeof(buf));
    }
    *val=atoi(buf);
    return p;
}

static BOOL LoadRC(const wchar_t *path) {
    char pathA[MAX_PATH];
    WideCharToMultiByte(CP_ACP,0,path,-1,pathA,MAX_PATH,NULL,NULL);
    FILE *f = fopen(pathA,"r");
    if(!f){
        MessageBoxW(g_hwndMain,L"Cannot open file.",L"Error",MB_OK|MB_ICONERROR);
        return FALSE;
    }

    /* Reset project */
    g_nCtrl=0; g_selIdx=-1;
    g_canvasW=640; g_canvasH=480;
    strcpy(g_dlgId,"IDD_DIALOG1");
    strcpy(g_dlgCaption,"My Dialog");
    sym_clear();

    char line[1024];
    BOOL inBlock = FALSE;   /* between BEGIN and END */
    BOOL foundDlg = FALSE;

    while(fgets(line, sizeof(line), f)){
        /* strip trailing newline */
        int len=(int)strlen(line);
        while(len>0&&(line[len-1]=='\r'||line[len-1]=='\n')) line[--len]=0;

        const char *p = sk(line);

        /* Skip blank / comment lines */
        if(!*p || strncmp(p,"//",2)==0 || *p=='#'){
            /* Harvest #define NAME VALUE for symbol table */
            if(strncmp(p,"#define",7)==0){
                char name[64]; int val=0;
                p+=7;
                p=sk(p);
                p=rdtok(p,name,sizeof(name));
                p=sk(p);
                /* value may be hex */
                if(*p=='0'&&(*(p+1)=='x'||*(p+1)=='X'))
                    val=(int)strtol(p,NULL,16);
                else
                    val=atoi(p);
                if(name[0]) sym_add(name,val);
            }
            continue;
        }

        /* Detect END */
        if(strncmp(p,"END",3)==0 && (p[3]==0||isspace((unsigned char)p[3]))){
            inBlock=FALSE;
            break;
        }

        /* Detect BEGIN */
        if(strncmp(p,"BEGIN",5)==0 && (p[5]==0||isspace((unsigned char)p[5]))){
            inBlock=TRUE;
            continue;
        }

        /* Skip STYLE / CAPTION / FONT / LANGUAGE / #if / EXSTYLE lines */
        if(strncmp(p,"STYLE",5)==0||strncmp(p,"CAPTION",7)==0||
           strncmp(p,"FONT",4)==0||strncmp(p,"LANGUAGE",8)==0||
           strncmp(p,"EXSTYLE",7)==0||strncmp(p,"#if",3)==0||
           strncmp(p,"#endif",6)==0||strncmp(p,"#undef",6)==0)
            continue;

        /* Detect DIALOG / DIALOGEX header (not inside block) */
        if(!inBlock && !foundDlg){
            /* Pattern: ID DIALOG[EX] x, y, cx, cy */
            char tok1[64], tok2[64];
            const char *q = rdtok(p, tok1, sizeof(tok1)); /* dialog ID */
            q = sk(q);
            q = rdtok(q, tok2, sizeof(tok2));              /* DIALOG or DIALOGEX */
            if(!strcmp(tok2,"DIALOG")||!strcmp(tok2,"DIALOGEX")){
                strncpy(g_dlgId, tok1, sizeof(g_dlgId)-1);
                int dx=0,dy=0,dw=0,dh=0;
                q=skcomma(q); q=rdtok(q,tok1,sizeof(tok1)); dx=atoi(tok1);
                q=skcomma(q); q=rdtok(q,tok1,sizeof(tok1)); dy=atoi(tok1);
                q=skcomma(q); q=rdtok(q,tok1,sizeof(tok1)); dw=atoi(tok1);
                q=skcomma(q); q=rdtok(q,tok1,sizeof(tok1)); dh=atoi(tok1);
                (void)dx;(void)dy;
                g_canvasW = dlux_to_px(dw);
                g_canvasH = dluy_to_px(dh);
                foundDlg  = TRUE;
                continue;
            }
        }

        /* Harvest CAPTION for dialog */
        if(!inBlock && strncmp(p,"CAPTION",7)==0){
            char cap[256]="";
            rdstr(p+7,cap,sizeof(cap));
            strncpy(g_dlgCaption,cap,sizeof(g_dlgCaption)-1);
            continue;
        }

        if(!inBlock) continue;

        /* ── Parse control line ── */
        if(g_nCtrl>=MAX_CONTROLS) continue;

        char kw[32];
        const char *q = rdtok(p, kw, sizeof(kw));

        DesignCtrl c;
        memset(&c,0,sizeof(c));
        c.enabled=TRUE; c.visible=TRUE; c.tabstop=TRUE;

        char cap[256]="", idtok[64]="", classtok[64]="";
        int x=0,y=0,w=60,h=14;
        BOOL ok=FALSE;

        /* ── Control statements that have "caption", id, x, y, w, h ── */
        if(!strcmp(kw,"PUSHBUTTON")||!strcmp(kw,"DEFPUSHBUTTON")||
           !strcmp(kw,"LTEXT")||!strcmp(kw,"RTEXT")||!strcmp(kw,"CTEXT")||
           !strcmp(kw,"GROUPBOX")||!strcmp(kw,"CHECKBOX")||
           !strcmp(kw,"AUTORADIOBUTTON")||!strcmp(kw,"RADIOBUTTON"))
        {
            q=skcomma(rdstr(q,cap,sizeof(cap)));
            q=skcomma(rdtok(q,idtok,sizeof(idtok)));
            q=skcomma(rdtok(q,kw,sizeof(kw))); x=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); y=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); w=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); h=atoi(kw);
            ok=TRUE;

            const char *orig_kw=p;
            char kwbuf2[32]; rdtok(p,kwbuf2,sizeof(kwbuf2));
            if(!strcmp(kwbuf2,"PUSHBUTTON"))     c.type=CT_BUTTON;
            else if(!strcmp(kwbuf2,"DEFPUSHBUTTON")) c.type=CT_DEFBUTTON;
            else if(!strcmp(kwbuf2,"LTEXT")||
                    !strcmp(kwbuf2,"RTEXT")||
                    !strcmp(kwbuf2,"CTEXT"))      c.type=CT_LABEL;
            else if(!strcmp(kwbuf2,"GROUPBOX"))  c.type=CT_GROUPBOX;
            else if(!strcmp(kwbuf2,"CHECKBOX"))  c.type=CT_CHECKBOX;
            else                                 c.type=CT_RADIO;
            (void)orig_kw;
        }
        /* ── Statements that have id, x, y, w, h [, style] ── */
        else if(!strcmp(kw,"EDITTEXT")||!strcmp(kw,"LISTBOX")||
                !strcmp(kw,"COMBOBOX")||!strcmp(kw,"SCROLLBAR"))
        {
            char stylebuf[256]="";
            q=skcomma(rdtok(q,idtok,sizeof(idtok)));
            q=skcomma(rdtok(q,kw,sizeof(kw))); x=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); y=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); w=atoi(kw);
            q=skcomma(rdtok(q,kw,sizeof(kw))); h=atoi(kw);
            /* rest is optional style */
            q=skcomma(q); rdtok(q,stylebuf,sizeof(stylebuf));
            ok=TRUE;

            char kwbuf3[32]; rdtok(p,kwbuf3,sizeof(kwbuf3));
            if(!strcmp(kwbuf3,"EDITTEXT"))
                c.type = (strstr(stylebuf,"ES_MULTILINE") ? CT_MULTILINE_EDIT : CT_EDIT);
            else if(!strcmp(kwbuf3,"LISTBOX"))  c.type=CT_LISTBOX;
            else if(!strcmp(kwbuf3,"COMBOBOX")) c.type=CT_COMBOBOX;
            else { /* SCROLLBAR */
                q=skcomma(q);
                char sbstyle[64]=""; rdtok(q,sbstyle,sizeof(sbstyle));
                c.type = (strstr(stylebuf,"SBS_VERT")||strstr(sbstyle,"SBS_VERT"))
                         ? CT_VSCROLL : CT_HSCROLL;
            }
        }
        /* ── CONTROL "caption", id, "class", style, x, y, w, h ── */
        else if(!strcmp(kw,"CONTROL")){
            q=skcomma(rdstr(q,cap,sizeof(cap)));
            q=skcomma(rdtok(q,idtok,sizeof(idtok)));
            q=skcomma(rdstr(q,classtok,sizeof(classtok)));
            /* skip style tokens (eat until we've consumed 4 commas worth of coords) */
            /* style can contain | so we count commas manually */
            /* eat the style token(s) before the first coordinate */
            /* style is everything up to the next 4 integers */
            /* We'll eat tokens until we find 4 integers remaining */
            /* Simple approach: accumulate until we see 4 pure-int comma-groups */
            /* Easier: skip tokens while they contain non-digit chars (excluding '-') */
            {
                char tmp[64];
                /* read style — may be multi-token with | */
                const char *r2=sk(q);
                /* Read tokens until we hit a digit (coord) */
                while(*r2){
                    const char *prev=r2;
                    r2=sk(r2); if(!*r2) break;
                    /* peek */
                    if(isdigit((unsigned char)*r2)||*r2=='-'){
                        /* This is a coordinate — stop */
                        q=r2;
                        break;
                    }
                    /* eat style token(s) until comma */
                    while(*r2&&*r2!=',') r2++;
                    if(*r2==',') r2++;
                    q=r2;
                    (void)prev;
                }
            }
            q=rdtok(q,kw,sizeof(kw)); x=atoi(kw);
            q=skcomma(q); q=rdtok(q,kw,sizeof(kw)); y=atoi(kw);
            q=skcomma(q); q=rdtok(q,kw,sizeof(kw)); w=atoi(kw);
            q=skcomma(q); q=rdtok(q,kw,sizeof(kw)); h=atoi(kw);
            ok=TRUE;

            if(strstr(classtok,"msctls_progress32")) c.type=CT_PROGRESS;
            else if(strstr(classtok,"msctls_trackbar32")) c.type=CT_TRACKBAR;
            else if(strstr(classtok,"msctls_updown32"))   c.type=CT_SPIN;
            else if(strstr(classtok,"SysTabControl32"))   c.type=CT_TABCTRL;
            else { ok=FALSE; } /* unknown class */
        }

        if(!ok) continue;

        /* Populate DesignCtrl */
        strncpy(c.caption, cap,    sizeof(c.caption)-1);
        strncpy(c.id,      idtok,  sizeof(c.id)-1);
        if(!c.id[0]) sprintf(c.id,"IDC_CTRL%d",g_nCtrl+1);

        /* Convert DLUs back to pixels */
        c.x = dlux_to_px(x);
        c.y = dluy_to_px(y);
        c.w = dlux_to_px(w);
        c.h = dluy_to_px(h);
        if(c.w<4) c.w=4;
        if(c.h<4) c.h=4;

        g_ctrl[g_nCtrl++] = c;
    }

    fclose(f);
    wcscpy(g_currentFile, path);
    SetModified(FALSE);
    UpdatePropsFromCtrl();
    InvalidateCanvas();
    return TRUE;
}

/* ─── C code generation ──────────────────────────────────────────────────── */
static DWORD GetCtrlStyle(DesignCtrl *c){
    DWORD s=WS_CHILD;
    if(c->visible) s|=WS_VISIBLE;
    if(c->tabstop) s|=WS_TABSTOP;
    if(!c->enabled) s|=WS_DISABLED;
    switch(c->type){
        case CT_BUTTON:      s|=BS_PUSHBUTTON; break;
        case CT_DEFBUTTON:   s|=BS_DEFPUSHBUTTON; break;
        case CT_EDIT:        s|=ES_AUTOHSCROLL|WS_BORDER; break;
        case CT_MULTILINE_EDIT:s|=ES_MULTILINE|ES_AUTOVSCROLL|WS_BORDER|WS_VSCROLL; break;
        case CT_LABEL:       s|=SS_LEFT; break;
        case CT_GROUPBOX:    s|=BS_GROUPBOX; break;
        case CT_CHECKBOX:    s|=BS_AUTOCHECKBOX; break;
        case CT_RADIO:       s|=BS_AUTORADIOBUTTON; break;
        case CT_LISTBOX:     s|=LBS_STANDARD|WS_BORDER; break;
        case CT_COMBOBOX:    s|=CBS_DROPDOWNLIST|WS_VSCROLL; break;
        case CT_HSCROLL:     s|=SBS_HORZ; break;
        case CT_VSCROLL:     s|=SBS_VERT; break;
        case CT_TRACKBAR:    s|=TBS_AUTOTICKS; break;
        case CT_SPIN:        s|=UDS_SETBUDDYINT|UDS_ALIGNRIGHT; break;
        case CT_TABCTRL:     s|=TCS_TABS; break;
        default: break;
    }
    return s;
}

static void StyleToStr(DWORD s, char *out, int sz){
    char tmp[512]={0}; int first=1;
#define ADD(x) do{if(!first)strcat(tmp,"|");strcat(tmp,x);first=0;}while(0)
    if(s&WS_CHILD)    ADD("WS_CHILD");
    if(s&WS_VISIBLE)  ADD("WS_VISIBLE");
    if(s&WS_DISABLED) ADD("WS_DISABLED");
    if(s&WS_TABSTOP)  ADD("WS_TABSTOP");
    if(s&WS_BORDER)   ADD("WS_BORDER");
    if(s&WS_VSCROLL)  ADD("WS_VSCROLL");
    if(s&BS_PUSHBUTTON)    ADD("BS_PUSHBUTTON");
    if(s&BS_DEFPUSHBUTTON) ADD("BS_DEFPUSHBUTTON");
    if(s&BS_GROUPBOX)      ADD("BS_GROUPBOX");
    if(s&BS_AUTOCHECKBOX)  ADD("BS_AUTOCHECKBOX");
    if(s&BS_AUTORADIOBUTTON) ADD("BS_AUTORADIOBUTTON");
    if(s&ES_MULTILINE)     ADD("ES_MULTILINE");
    if(s&ES_AUTOHSCROLL)   ADD("ES_AUTOHSCROLL");
    if(s&ES_AUTOVSCROLL)   ADD("ES_AUTOVSCROLL");
    if(s&SS_LEFT)          ADD("SS_LEFT");
    if(s&LBS_STANDARD)     ADD("LBS_STANDARD");
    if(s&CBS_DROPDOWNLIST) ADD("CBS_DROPDOWNLIST");
    if(s&SBS_HORZ)         ADD("SBS_HORZ");
    if(s&SBS_VERT)         ADD("SBS_VERT");
    if(s&TBS_AUTOTICKS)    ADD("TBS_AUTOTICKS");
    if(s&UDS_SETBUDDYINT)  ADD("UDS_SETBUDDYINT");
    if(s&TCS_TABS)         ADD("TCS_TABS");
#undef ADD
    strncpy(out, tmp[0]?tmp:"WS_CHILD", sz); out[sz-1]=0;
}

static void GenerateCode(void){
    OPENFILENAMEW ofn={0};
    wchar_t szFile[MAX_PATH]=L"dialog.c";
    ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=g_hwndMain;
    ofn.lpstrFile=szFile; ofn.nMaxFile=MAX_PATH;
    ofn.lpstrFilter=L"C Source Files\0*.c\0All Files\0*.*\0";
    ofn.lpstrDefExt=L"c";
    ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
    if(!GetSaveFileNameW(&ofn)) return;

    char pathA[MAX_PATH];
    WideCharToMultiByte(CP_ACP,0,szFile,-1,pathA,MAX_PATH,NULL,NULL);
    FILE *f=fopen(pathA,"w");
    if(!f){MessageBoxW(g_hwndMain,L"Cannot write file.",L"Error",MB_OK|MB_ICONERROR);return;}

    fprintf(f,
        "/*\n * Generated by Win32 GUI Designer\n"
        " * Compile: gcc -o program.exe dialog.c -lgdi32 -lcomctl32 -mwindows\n */\n\n"
        "#define UNICODE\n#define _UNICODE\n"
        "#include <windows.h>\n#include <commctrl.h>\n\n"
        "/* Control IDs */\n");
    for(int i=0;i<g_nCtrl;i++)
        fprintf(f,"#define %-40s %d\n",g_ctrl[i].id,1000+i);
    fprintf(f,"\n#define CANVAS_W %d\n#define CANVAS_H %d\n\n",g_canvasW,g_canvasH);
    fprintf(f,"static HWND g_controls[%d];\n\n"
              "static void CreateControls(HWND hParent)\n{\n"
              "    HINSTANCE hInst=(HINSTANCE)GetWindowLongPtr(hParent,GWLP_HINSTANCE);\n",
              g_nCtrl>0?g_nCtrl:1);

    char stbuf[512];
    for(int i=0;i<g_nCtrl;i++){
        DesignCtrl *c=&g_ctrl[i];
        DWORD s=GetCtrlStyle(c);
        StyleToStr(s,stbuf,sizeof(stbuf));
        fprintf(f,"\n    /* %s (%ls) */\n"
            "    g_controls[%d]=CreateWindow(TEXT(\"%ls\"),TEXT(\"%s\"),\n"
            "        %s,\n        %d,%d,%d,%d,\n"
            "        hParent,(HMENU)(UINT_PTR)%s,hInst,NULL);\n",
            c->id,CTRL_NAME[c->type],i,
            CTRL_CLASS[c->type],c->caption,stbuf,
            c->x,c->y,c->w,c->h,c->id);
    }

    fprintf(f,"}\n\n"
        "LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)\n{\n"
        "    switch(msg){\n"
        "    case WM_CREATE: CreateControls(hwnd); return 0;\n"
        "    case WM_COMMAND:\n        switch(LOWORD(wp)){\n");
    for(int i=0;i<g_nCtrl;i++)
        fprintf(f,"        case %s: /* TODO */ break;\n",g_ctrl[i].id);
    fprintf(f,"        }\n        return 0;\n"
        "    case WM_DESTROY: PostQuitMessage(0); return 0;\n"
        "    }\n    return DefWindowProc(hwnd,msg,wp,lp);\n}\n\n"
        "int WINAPI WinMain(HINSTANCE hInst,HINSTANCE hPrev,LPSTR lpCmd,int nCmdShow)\n{\n"
        "    (void)hPrev;(void)lpCmd;\n"
        "    INITCOMMONCONTROLSEX icc={sizeof(icc),ICC_WIN95_CLASSES|ICC_BAR_CLASSES};\n"
        "    InitCommonControlsEx(&icc);\n"
        "    WNDCLASSW wc={0};\n"
        "    wc.lpfnWndProc=WndProc; wc.hInstance=hInst;\n"
        "    wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);\n"
        "    wc.lpszClassName=L\"MainWnd\"; wc.hCursor=LoadCursor(NULL,IDC_ARROW);\n"
        "    wc.hIcon=LoadIcon(NULL,IDI_APPLICATION);\n"
        "    RegisterClassW(&wc);\n"
        "    HWND hwnd=CreateWindowW(L\"MainWnd\",L\"%s\",WS_OVERLAPPEDWINDOW,\n"
        "        CW_USEDEFAULT,CW_USEDEFAULT,%d+16,%d+39,NULL,NULL,hInst,NULL);\n"
        "    ShowWindow(hwnd,nCmdShow); UpdateWindow(hwnd);\n"
        "    MSG msg2;\n"
        "    while(GetMessage(&msg2,NULL,0,0)){TranslateMessage(&msg2);DispatchMessage(&msg2);}\n"
        "    return (int)msg2.wParam;\n}\n",
        g_dlgCaption, g_canvasW, g_canvasH);

    fclose(f);
    wchar_t info[MAX_PATH+64];
    swprintf(info,MAX_PATH+64,L"Code saved to:\n%s",szFile);
    MessageBoxW(g_hwndMain,info,L"Code Generated",MB_OK|MB_ICONINFORMATION);
}

/* ─── Help editor ────────────────────────────────────────────────────────── */

/* Build the path  <exedir>\Help.txt */
static void GetHelpFilePath(wchar_t *out, int sz) {
    GetModuleFileNameW(NULL, out, sz);
    wchar_t *slash = wcsrchr(out, L'\\');
    if (slash) *(slash+1) = 0; else wcscpy(out, L".\\");
    wcsncat(out, L"Help.txt", sz - (int)wcslen(out) - 1);
}

/* Read Help.txt into the edit control; returns FALSE if file not found */
static BOOL HelpLoad(HWND hEdit) {
    wchar_t path[MAX_PATH];
    GetHelpFilePath(path, MAX_PATH);

    FILE *f = _wfopen(path, L"rb");
    if (!f) {
        /* Seed with a starter template */
        SetWindowTextW(hEdit,
            L"Win32 GUI Designer — Help\r\n"
            L"==========================\r\n\r\n"
            L"Getting Started\r\n"
            L"---------------\r\n"
            L"1. Drag a control from the Toolbox onto the Canvas.\r\n"
            L"2. Select a control to edit its properties on the right.\r\n"
            L"3. Press Delete to remove the selected control.\r\n"
            L"4. Use File > Save to save your layout as a .rc file.\r\n"
            L"5. Click Generate C Code to produce a compilable .c file.\r\n\r\n"
            L"Keyboard Shortcuts\r\n"
            L"------------------\r\n"
            L"  Ctrl+N  New project\r\n"
            L"  Ctrl+O  Open .rc file\r\n"
            L"  Ctrl+S  Save\r\n"
            L"  Delete  Remove selected control\r\n"
            L"  Escape  Cancel drag\r\n\r\n"
            L"Edit this file and click Save to update Help.txt.\r\n"
        );
        return FALSE;
    }

    /* Read entire file */
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = (char *)malloc(len + 4);
    if (!buf) { fclose(f); return FALSE; }
    size_t got = fread(buf, 1, len, f);
    fclose(f);
    buf[got] = 0;

    /* Convert to wide, expand bare \n to \r\n for the edit control */
    int wlen = MultiByteToWideChar(CP_UTF8, 0, buf, -1, NULL, 0);
    wchar_t *wbuf = (wchar_t *)malloc((wlen + 4) * sizeof(wchar_t));
    if (!wbuf) { free(buf); return FALSE; }
    MultiByteToWideChar(CP_UTF8, 0, buf, -1, wbuf, wlen);
    free(buf);

    /* Expand \n → \r\n (edit control needs CRLF) */
    int count = 0;
    for (int i = 0; wbuf[i]; i++) if (wbuf[i]==L'\n') count++;
    wchar_t *crlf = (wchar_t *)malloc((wlen + count + 4) * sizeof(wchar_t));
    if (!crlf) { free(wbuf); return FALSE; }
    int j = 0;
    for (int i = 0; wbuf[i]; i++) {
        if (wbuf[i]==L'\n' && (i==0 || wbuf[i-1]!=L'\r'))
            crlf[j++] = L'\r';
        crlf[j++] = wbuf[i];
    }
    crlf[j] = 0;
    free(wbuf);

    SetWindowTextW(hEdit, crlf);
    free(crlf);
    return TRUE;
}

/* Save the edit control contents to Help.txt (UTF-8, LF line endings) */
static BOOL HelpSave(HWND hEdit, HWND hStatus) {
    wchar_t path[MAX_PATH];
    GetHelpFilePath(path, MAX_PATH);

    int wlen = GetWindowTextLengthW(hEdit) + 2;
    wchar_t *wbuf = (wchar_t *)malloc(wlen * sizeof(wchar_t));
    if (!wbuf) return FALSE;
    GetWindowTextW(hEdit, wbuf, wlen);

    /* Strip \r (store LF-only) */
    int j = 0;
    for (int i = 0; wbuf[i]; i++)
        if (wbuf[i] != L'\r') wbuf[j++] = wbuf[i];
    wbuf[j] = 0;

    int u8len = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, NULL, 0, NULL, NULL);
    char *u8 = (char *)malloc(u8len + 2);
    if (!u8) { free(wbuf); return FALSE; }
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, u8, u8len, NULL, NULL);
    free(wbuf);

    FILE *f = _wfopen(path, L"wb");
    if (!f) {
        free(u8);
        MessageBoxW(g_hwndHelp, L"Could not write Help.txt.", L"Save Error", MB_OK|MB_ICONERROR);
        return FALSE;
    }
    fwrite(u8, 1, strlen(u8), f);
    fclose(f);
    free(u8);

    /* Update status bar */
    wchar_t msg[MAX_PATH+32];
    swprintf(msg, MAX_PATH+32, L"Saved: %s", path);
    SetWindowTextW(hStatus, msg);
    /* Mark edit clean (no dirty flag needed — we just saved) */
    SendMessage(hEdit, EM_SETMODIFY, FALSE, 0);
    return TRUE;
}

/* Help editor window procedure */
LRESULT CALLBACK HelpWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    static HWND s_edit = NULL, s_save = NULL, s_close = NULL, s_status = NULL;

    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = ((LPCREATESTRUCT)lp)->hInstance;
        HFONT hfUI = CreateFontA(14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
            DEFAULT_PITCH,"Segoe UI");
        HFONT hfMono = CreateFontA(14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
            FIXED_PITCH,"Consolas");

        /* Multiline edit */
        s_edit = CreateWindowW(L"EDIT", L"",
            WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|WS_HSCROLL|
            ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL|ES_WANTRETURN|ES_NOHIDESEL,
            0,0,100,100, hwnd, (HMENU)IDC_HELPEDIT, hInst, NULL);
        SendMessage(s_edit, WM_SETFONT, (WPARAM)hfMono, TRUE);
        SendMessage(s_edit, EM_SETLIMITTEXT, (WPARAM)0x7FFFFF, 0);

        /* Bottom buttons */
        s_save = CreateWindowW(L"BUTTON", L"Save",
            WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,
            0,0,80,28, hwnd, (HMENU)IDC_HELPSAVE, hInst, NULL);
        SendMessage(s_save, WM_SETFONT, (WPARAM)hfUI, TRUE);

        s_close = CreateWindowW(L"BUTTON", L"Close",
            WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
            0,0,80,28, hwnd, (HMENU)IDC_HELPCLOSE, hInst, NULL);
        SendMessage(s_close, WM_SETFONT, (WPARAM)hfUI, TRUE);

        /* Status bar */
        s_status = CreateWindowW(L"STATIC", L"",
            WS_CHILD|WS_VISIBLE|SS_LEFT|SS_SUNKEN,
            0,0,100,22, hwnd, (HMENU)IDC_HELPSTATUS, hInst, NULL);
        SendMessage(s_status, WM_SETFONT, (WPARAM)hfUI, TRUE);

        /* Load file */
        if (HelpLoad(s_edit)) {
            wchar_t path[MAX_PATH], stat[MAX_PATH+32];
            GetHelpFilePath(path, MAX_PATH);
            swprintf(stat, MAX_PATH+32, L"Loaded: %s", path);
            SetWindowTextW(s_status, stat);
        } else {
            wchar_t path[MAX_PATH], stat[MAX_PATH+64];
            GetHelpFilePath(path, MAX_PATH);
            swprintf(stat, MAX_PATH+64, L"New file (not yet saved): %s", path);
            SetWindowTextW(s_status, stat);
        }
        SendMessage(s_edit, EM_SETMODIFY, FALSE, 0);
        return 0;
    }

    case WM_SIZE: {
        int w = LOWORD(lp), h = HIWORD(lp);
        int barH = 36, statH = 22;
        int btnW = 88, btnPad = 8;
        /* Edit fills top area */
        MoveWindow(s_edit,   0, 0, w, h - barH - statH, TRUE);
        /* Button row */
        int by = h - barH - statH + 4;
        MoveWindow(s_save,   btnPad,            by, btnW, 28, TRUE);
        MoveWindow(s_close,  btnPad*2 + btnW,   by, btnW, 28, TRUE);
        /* Status */
        MoveWindow(s_status, 0, h - statH, w, statH, TRUE);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == IDC_HELPSAVE) {
            HelpSave(s_edit, s_status);
        } else if (LOWORD(wp) == IDC_HELPCLOSE) {
            SendMessage(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;

    case WM_CLOSE: {
        /* Prompt if unsaved changes */
        if (SendMessage(s_edit, EM_GETMODIFY, 0, 0)) {
            int r = MessageBoxW(hwnd,
                L"Help.txt has unsaved changes.\nSave before closing?",
                L"Help Editor", MB_YESNOCANCEL|MB_ICONQUESTION);
            if (r == IDCANCEL) return 0;
            if (r == IDYES) HelpSave(s_edit, s_status);
        }
        DestroyWindow(hwnd);
        return 0;
    }

    case WM_DESTROY:
        g_hwndHelp = NULL;
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = 400;
        mm->ptMinTrackSize.y = 300;
        return 0;
    }

    case WM_KEYDOWN:
        if ((GetKeyState(VK_CONTROL) & 0x8000) && wp == 'S') {
            HelpSave(s_edit, s_status);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* Open (or bring to front) the Help editor window */
static void ShowHelpEditor(void) {
    if (g_hwndHelp && IsWindow(g_hwndHelp)) {
        SetForegroundWindow(g_hwndHelp);
        return;
    }

    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(g_hwndMain, GWLP_HINSTANCE);

    /* Register class once */
    WNDCLASSW wc = {0};
    wc.lpfnWndProc   = HelpWndProc;
    wc.hInstance     = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.lpszClassName = L"DesignerHelp";
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon         = LoadIcon(NULL, IDI_INFORMATION);
    wc.style         = CS_HREDRAW|CS_VREDRAW;
    RegisterClassW(&wc); /* silently fails if already registered */

    wchar_t path[MAX_PATH], title[MAX_PATH+32];
    GetHelpFilePath(path, MAX_PATH);
    swprintf(title, MAX_PATH+32, L"Help Editor — %s", path);

    g_hwndHelp = CreateWindowW(L"DesignerHelp", title,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 680, 520,
        g_hwndMain, NULL, hInst, NULL);

    ShowWindow(g_hwndHelp, SW_SHOW);
    UpdateWindow(g_hwndHelp);
}

/* ─── Canvas drawing ─────────────────────────────────────────────────────── */
static void DrawHandle(HDC hdc,int x,int y){
    RECT r={x,y,x+HANDLE_SIZE,y+HANDLE_SIZE};
    HBRUSH hb=CreateSolidBrush(RGB(0,120,215));
    FillRect(hdc,&r,hb); DeleteObject(hb);
    FrameRect(hdc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
}

static void DrawControl(HDC hdc,int idx,BOOL sel){
    DesignCtrl *c=&g_ctrl[idx];
    RECT r={c->x,c->y,c->x+c->w,c->y+c->h};

    COLORREF bg=c->visible?RGB(240,240,240):RGB(200,200,200);
    switch(c->type){
        case CT_BUTTON: case CT_DEFBUTTON: bg=RGB(225,225,225); break;
        case CT_EDIT: case CT_MULTILINE_EDIT: bg=RGB(255,255,255); break;
        default: break;
    }

    if(sel){
        RECT sh={r.left+3,r.top+3,r.right+3,r.bottom+3};
        HBRUSH hbs=CreateSolidBrush(RGB(0,80,160));
        FrameRect(hdc,&sh,hbs); DeleteObject(hbs);
    }

    HBRUSH hbg=CreateSolidBrush(bg);
    FillRect(hdc,&r,hbg); DeleteObject(hbg);

    HPEN hp=CreatePen(PS_SOLID,sel?2:1,sel?RGB(0,120,215):RGB(120,120,120));
    HPEN hop=(HPEN)SelectObject(hdc,hp);
    HBRUSH hbn=(HBRUSH)SelectObject(hdc,GetStockObject(NULL_BRUSH));

    if(c->type==CT_GROUPBOX){
        MoveToEx(hdc,r.left,r.top+8,NULL);
        LineTo(hdc,r.left,r.bottom); LineTo(hdc,r.right,r.bottom);
        LineTo(hdc,r.right,r.top+8);
    } else {
        Rectangle(hdc,r.left,r.top,r.right,r.bottom);
    }
    SelectObject(hdc,hop); SelectObject(hdc,hbn); DeleteObject(hp);

    SetBkMode(hdc,TRANSPARENT);
    SetTextColor(hdc,c->visible?RGB(0,0,0):RGB(150,150,150));
    char disp[300];
    snprintf(disp,sizeof(disp),"%s",c->caption[0]?c->caption:c->id);
    RECT tr=r; InflateRect(&tr,-4,-2);

    switch(c->type){
        case CT_BUTTON:
            DrawEdge(hdc,&r,EDGE_RAISED,BF_RECT);
            DrawTextA(hdc,disp,-1,&tr,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;
        case CT_DEFBUTTON:{
            DrawEdge(hdc,&r,EDGE_RAISED,BF_RECT);
            RECT in=r; InflateRect(&in,-2,-2);
            HPEN hp2=CreatePen(PS_SOLID,1,RGB(0,0,0));
            HPEN hop2=(HPEN)SelectObject(hdc,hp2);
            HBRUSH hbn2=(HBRUSH)SelectObject(hdc,GetStockObject(NULL_BRUSH));
            Rectangle(hdc,in.left,in.top,in.right,in.bottom);
            SelectObject(hdc,hop2); SelectObject(hdc,hbn2); DeleteObject(hp2);
            DrawTextA(hdc,disp,-1,&tr,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_EDIT:
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            DrawTextA(hdc,disp,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE); break;
        case CT_MULTILINE_EDIT:
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            DrawTextA(hdc,disp,-1,&tr,DT_LEFT|DT_TOP|DT_WORDBREAK); break;
        case CT_LABEL:
            DrawTextA(hdc,disp,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE); break;
        case CT_GROUPBOX:{
            RECT cap={r.left+8,r.top-1,r.left+8+200,r.top+16};
            SetBkMode(hdc,OPAQUE); SetBkColor(hdc,RGB(240,240,240));
            DrawTextA(hdc,disp,-1,&cap,DT_LEFT|DT_TOP|DT_SINGLELINE);
            SetBkMode(hdc,TRANSPARENT); break;}
        case CT_CHECKBOX:{
            int cy2=(r.top+r.bottom)/2;
            RECT box={r.left+2,cy2-7,r.left+16,cy2+7};
            DrawEdge(hdc,&box,EDGE_SUNKEN,BF_RECT);
            RECT cap2={r.left+20,r.top,r.right,r.bottom};
            DrawTextA(hdc,disp,-1,&cap2,DT_LEFT|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_RADIO:{
            int cy3=(r.top+r.bottom)/2;
            HPEN hcP=CreatePen(PS_SOLID,1,RGB(80,80,80));
            HPEN hcPo=(HPEN)SelectObject(hdc,hcP);
            HBRUSH hcB=(HBRUSH)SelectObject(hdc,GetStockObject(WHITE_BRUSH));
            Ellipse(hdc,r.left+2,cy3-7,r.left+16,cy3+7);
            SelectObject(hdc,hcPo); SelectObject(hdc,hcB); DeleteObject(hcP);
            RECT cap3={r.left+20,r.top,r.right,r.bottom};
            DrawTextA(hdc,disp,-1,&cap3,DT_LEFT|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_LISTBOX:
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            SetTextColor(hdc,RGB(120,120,120));
            DrawTextA(hdc,"(List Box)",-1,&tr,DT_LEFT|DT_TOP|DT_SINGLELINE); break;
        case CT_COMBOBOX:{
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            RECT btn={r.right-18,r.top,r.right,r.bottom};
            DrawEdge(hdc,&btn,EDGE_RAISED,BF_RECT);
            DrawTextA(hdc,"v",-1,&btn,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            RECT cap4={r.left+3,r.top,r.right-20,r.bottom};
            DrawTextA(hdc,disp,-1,&cap4,DT_LEFT|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_HSCROLL:{
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            RECT la={r.left,r.top,r.left+16,r.bottom};
            RECT ra2={r.right-16,r.top,r.right,r.bottom};
            DrawEdge(hdc,&la,EDGE_RAISED,BF_RECT); DrawEdge(hdc,&ra2,EDGE_RAISED,BF_RECT);
            DrawTextA(hdc,"<",-1,&la,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            DrawTextA(hdc,">",-1,&ra2,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_VSCROLL:{
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            RECT ta={r.left,r.top,r.right,r.top+16};
            RECT ba={r.left,r.bottom-16,r.right,r.bottom};
            DrawEdge(hdc,&ta,EDGE_RAISED,BF_RECT); DrawEdge(hdc,&ba,EDGE_RAISED,BF_RECT);
            DrawTextA(hdc,"^",-1,&ta,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            DrawTextA(hdc,"v",-1,&ba,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_PROGRESS:{
            DrawEdge(hdc,&r,EDGE_SUNKEN,BF_RECT);
            RECT fill={r.left+2,r.top+2,r.left+2+(r.right-r.left-4)/3,r.bottom-2};
            HBRUSH hbf=CreateSolidBrush(RGB(6,176,37));
            FillRect(hdc,&fill,hbf); DeleteObject(hbf); break;}
        case CT_TRACKBAR:{
            int mY=(r.top+r.bottom)/2;
            HPEN htp=CreatePen(PS_SOLID,2,RGB(80,80,80));
            HPEN htop=(HPEN)SelectObject(hdc,htp);
            MoveToEx(hdc,r.left+8,mY,NULL); LineTo(hdc,r.right-8,mY);
            SelectObject(hdc,htop); DeleteObject(htp);
            RECT th={r.left+(r.right-r.left)/3-6,mY-8,r.left+(r.right-r.left)/3+6,mY+8};
            DrawEdge(hdc,&th,EDGE_RAISED,BF_RECT); break;}
        case CT_SPIN:{
            DrawEdge(hdc,&r,EDGE_RAISED,BF_RECT);
            int mY2=(r.top+r.bottom)/2;
            RECT u={r.left,r.top,r.right,mY2},d={r.left,mY2,r.right,r.bottom};
            DrawTextA(hdc,"^",-1,&u,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            DrawTextA(hdc,"v",-1,&d,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;}
        case CT_TABCTRL:{
            RECT t1={r.left+2,r.top,r.left+70,r.top+22};
            DrawEdge(hdc,&t1,EDGE_RAISED,BF_RECT);
            DrawTextA(hdc,disp[0]?disp:"Tab1",-1,&t1,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            RECT t2={r.left+72,r.top,r.left+142,r.top+22};
            SetBkMode(hdc,OPAQUE); SetBkColor(hdc,RGB(240,240,240));
            DrawTextA(hdc,"Tab2",-1,&t2,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            SetBkMode(hdc,TRANSPARENT);
            RECT body={r.left,r.top+20,r.right,r.bottom};
            DrawEdge(hdc,&body,EDGE_RAISED,BF_RECT); break;}
        default:
            DrawTextA(hdc,disp,-1,&tr,DT_CENTER|DT_VCENTER|DT_SINGLELINE); break;
    }

    /* Type badge */
    if(c->type!=CT_LABEL&&c->type!=CT_GROUPBOX){
        HFONT hf=CreateFontA(9,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,NULL);
        HFONT hofOld=(HFONT)SelectObject(hdc,hf);
        SetTextColor(hdc,RGB(100,100,100));
        char lbl[80]; snprintf(lbl,sizeof(lbl),"[%ls]",CTRL_NAME[c->type]);
        TextOutA(hdc,r.left+2,r.top+1,lbl,(int)strlen(lbl));
        SelectObject(hdc,hofOld); DeleteObject(hf);
    }

    /* Resize handles */
    if(sel) for(int h=0;h<8;h++){RECT hr;GetHandleRect(idx,h,&hr);DrawHandle(hdc,hr.left,hr.top);}
}

static void DrawCanvas(HDC hdc,RECT *rc){
    HBRUSH hbBg=CreateSolidBrush(RGB(95,95,95));
    FillRect(hdc,rc,hbBg); DeleteObject(hbBg);

    RECT canvas={8,8,8+g_canvasW,8+g_canvasH};
    RECT shadow={12,12,12+g_canvasW,12+g_canvasH};
    HBRUSH hbSh=CreateSolidBrush(RGB(20,20,20));
    FillRect(hdc,&shadow,hbSh); DeleteObject(hbSh);
    HBRUSH hbCv=CreateSolidBrush(RGB(240,240,240));
    FillRect(hdc,&canvas,hbCv); DeleteObject(hbCv);

    /* Grid dots */
    for(int gx=8;gx<8+g_canvasW;gx+=10)
        for(int gy=8;gy<8+g_canvasH;gy+=10)
            SetPixel(hdc,gx,gy,RGB(190,190,190));

    HPEN hborder=CreatePen(PS_SOLID,1,RGB(70,70,70));
    HPEN holdpen=(HPEN)SelectObject(hdc,hborder);
    HBRUSH holdBr=(HBRUSH)SelectObject(hdc,GetStockObject(NULL_BRUSH));
    Rectangle(hdc,canvas.left,canvas.top,canvas.right,canvas.bottom);
    SelectObject(hdc,holdpen); SelectObject(hdc,holdBr); DeleteObject(hborder);

    /* Resize grip */
    {
        int gx=canvas.right,gy=canvas.bottom;
        HPEN hgp=CreatePen(PS_SOLID,1,RGB(80,80,80));
        HPEN hgop=(HPEN)SelectObject(hdc,hgp);
        for(int d=3;d<=11;d+=4){MoveToEx(hdc,gx,gy-d,NULL);LineTo(hdc,gx+d+1,gy+1);}
        SelectObject(hdc,hgop); DeleteObject(hgp);
    }

    /* Controls */
    int ox=canvas.left,oy=canvas.top;
    for(int i=0;i<g_nCtrl;i++){
        if(i==g_selIdx) continue;
        g_ctrl[i].x+=ox; g_ctrl[i].y+=oy;
        DrawControl(hdc,i,FALSE);
        g_ctrl[i].x-=ox; g_ctrl[i].y-=oy;
    }
    if(g_selIdx>=0&&g_selIdx<g_nCtrl){
        g_ctrl[g_selIdx].x+=ox; g_ctrl[g_selIdx].y+=oy;
        DrawControl(hdc,g_selIdx,TRUE);
        g_ctrl[g_selIdx].x-=ox; g_ctrl[g_selIdx].y-=oy;
    }

    /* Ghost */
    if(g_dragState==DRAG_FROM_TOOL&&g_dragToolIdx>=0){
        int gw=CTRL_DEF_W[g_dragToolIdx],gh=CTRL_DEF_H[g_dragToolIdx];
        RECT gr={g_ghostPt.x-gw/2,g_ghostPt.y-gh/2,g_ghostPt.x+gw/2,g_ghostPt.y+gh/2};
        HPEN hgp2=CreatePen(PS_DASH,1,RGB(0,120,215));
        HPEN holdgp=(HPEN)SelectObject(hdc,hgp2);
        HBRUSH holdgb=(HBRUSH)SelectObject(hdc,GetStockObject(NULL_BRUSH));
        Rectangle(hdc,gr.left,gr.top,gr.right,gr.bottom);
        SelectObject(hdc,holdgp); SelectObject(hdc,holdgb); DeleteObject(hgp2);
        SetBkMode(hdc,TRANSPARENT);
        SetTextColor(hdc,RGB(0,80,160));
        DrawTextW(hdc,CTRL_NAME[g_dragToolIdx],-1,&gr,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }

    /* Dimension label */
    {
        char dim[80];
        snprintf(dim,sizeof(dim),"Canvas: %d \xd7 %d px  (%d \xd7 %d DLU)",
            g_canvasW,g_canvasH,px_to_dlux(g_canvasW),px_to_dluy(g_canvasH));
        SetTextColor(hdc,RGB(220,220,220));
        SetBkMode(hdc,TRANSPARENT);
        TextOutA(hdc,canvas.left,canvas.bottom+4,dim,(int)strlen(dim));
    }
}

/* ─── Canvas window procedure ────────────────────────────────────────────── */
LRESULT CALLBACK CanvasWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_ERASEBKGND: return 1;

    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC hdc=BeginPaint(hwnd,&ps);
        RECT rc; GetClientRect(hwnd,&rc);
        HDC hdcM=CreateCompatibleDC(hdc);
        HBITMAP hbm=CreateCompatibleBitmap(hdc,rc.right,rc.bottom);
        HBITMAP holdBm=(HBITMAP)SelectObject(hdcM,hbm);
        DrawCanvas(hdcM,&rc);
        BitBlt(hdc,0,0,rc.right,rc.bottom,hdcM,0,0,SRCCOPY);
        SelectObject(hdcM,holdBm); DeleteObject(hbm); DeleteDC(hdcM);
        EndPaint(hwnd,&ps);
        return 0;}

    case WM_LBUTTONDOWN:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
        SetFocus(hwnd);
        int ox=8,oy=8;
        POINT cpt={pt.x-ox,pt.y-oy};

        /* Canvas resize grip */
        if(pt.x>=ox+g_canvasW&&pt.x<=ox+g_canvasW+14&&
           pt.y>=oy+g_canvasH&&pt.y<=oy+g_canvasH+14){
            g_dragState=DRAG_CANVAS_RES; g_dragStart=pt;
            SetCapture(hwnd); return 0;
        }

        if(cpt.x<0||cpt.y<0||cpt.x>=g_canvasW||cpt.y>=g_canvasH){
            SelectControl(-1); return 0;
        }

        /* Resize handles on selected */
        if(g_selIdx>=0){
            g_ctrl[g_selIdx].x+=ox; g_ctrl[g_selIdx].y+=oy;
            int h=HitTestHandle(g_selIdx,pt);
            g_ctrl[g_selIdx].x-=ox; g_ctrl[g_selIdx].y-=oy;
            if(h>=0){
                g_dragState=DRAG_RESIZE; g_dragHandle=h; g_dragStart=cpt;
                g_dragRect=(RECT){g_ctrl[g_selIdx].x,g_ctrl[g_selIdx].y,
                    g_ctrl[g_selIdx].x+g_ctrl[g_selIdx].w,
                    g_ctrl[g_selIdx].y+g_ctrl[g_selIdx].h};
                SetCapture(hwnd); return 0;
            }
        }

        /* Hit-test controls */
        for(int i=0;i<g_nCtrl;i++){g_ctrl[i].x+=ox;g_ctrl[i].y+=oy;}
        int hit=HitTestControls(pt);
        for(int i=0;i<g_nCtrl;i++){g_ctrl[i].x-=ox;g_ctrl[i].y-=oy;}

        if(hit>=0){
            SelectControl(hit);
            g_dragState=DRAG_MOVE; g_dragCtrlIdx=hit; g_dragStart=cpt;
            g_dragRect=(RECT){g_ctrl[hit].x,g_ctrl[hit].y,0,0};
            SetCapture(hwnd);
        } else {
            SelectControl(-1);
        }
        return 0;}

    case WM_MOUSEMOVE:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
        int ox=8,oy=8;
        POINT cpt={pt.x-ox,pt.y-oy};

        if(g_dragState==DRAG_FROM_TOOL){
            g_ghostPt=pt;
            SetCursor(LoadCursor(NULL,IDC_CROSS));
            InvalidateCanvas();
        } else if(g_dragState==DRAG_MOVE&&g_dragCtrlIdx>=0){
            int dx=cpt.x-g_dragStart.x,dy=cpt.y-g_dragStart.y;
            int nx=max(0,g_dragRect.left+dx),ny=max(0,g_dragRect.top+dy);
            nx=min(nx,g_canvasW-g_ctrl[g_dragCtrlIdx].w);
            ny=min(ny,g_canvasH-g_ctrl[g_dragCtrlIdx].h);
            g_ctrl[g_dragCtrlIdx].x=nx; g_ctrl[g_dragCtrlIdx].y=ny;
            UpdatePropsFromCtrl(); InvalidateCanvas();
            SetCursor(LoadCursor(NULL,IDC_SIZEALL));
        } else if(g_dragState==DRAG_RESIZE&&g_selIdx>=0){
            int dx=cpt.x-g_dragStart.x,dy=cpt.y-g_dragStart.y;
            DesignCtrl *c=&g_ctrl[g_selIdx];
            int nl=g_dragRect.left,nt=g_dragRect.top,nr=g_dragRect.right,nb=g_dragRect.bottom;
            switch(g_dragHandle){
                case H_NW:nl+=dx;nt+=dy;break; case H_N:nt+=dy;break;
                case H_NE:nr+=dx;nt+=dy;break; case H_E:nr+=dx;break;
                case H_SE:nr+=dx;nb+=dy;break; case H_S:nb+=dy;break;
                case H_SW:nl+=dx;nb+=dy;break; case H_W:nl+=dx;break;
            }
            if(nr-nl<8)nr=nl+8; if(nb-nt<8)nb=nt+8;
            nl=max(0,nl);nt=max(0,nt);nr=min(g_canvasW,nr);nb=min(g_canvasH,nb);
            c->x=nl;c->y=nt;c->w=nr-nl;c->h=nb-nt;
            UpdatePropsFromCtrl(); InvalidateCanvas();
            LPCWSTR curs[]={IDC_SIZENWSE,IDC_SIZENS,IDC_SIZENESW,IDC_SIZEWE,
                            IDC_SIZENWSE,IDC_SIZENS,IDC_SIZENESW,IDC_SIZEWE};
            SetCursor(LoadCursor(NULL,curs[g_dragHandle]));
        } else if(g_dragState==DRAG_CANVAS_RES){
            int dx=pt.x-g_dragStart.x,dy=pt.y-g_dragStart.y;
            g_canvasW=max(100,g_canvasW+dx); g_canvasH=max(80,g_canvasH+dy);
            g_dragStart=pt; InvalidateCanvas();
            SetCursor(LoadCursor(NULL,IDC_SIZENWSE));
        } else {
            if(g_selIdx>=0){
                g_ctrl[g_selIdx].x+=8;g_ctrl[g_selIdx].y+=8;
                int h=HitTestHandle(g_selIdx,pt);
                g_ctrl[g_selIdx].x-=8;g_ctrl[g_selIdx].y-=8;
                if(h>=0){
                    LPCWSTR curs[]={IDC_SIZENWSE,IDC_SIZENS,IDC_SIZENESW,IDC_SIZEWE,
                                    IDC_SIZENWSE,IDC_SIZENS,IDC_SIZENESW,IDC_SIZEWE};
                    SetCursor(LoadCursor(NULL,curs[h])); return 0;
                }
            }
            SetCursor(LoadCursor(NULL,IDC_ARROW));
        }
        (void)cpt;
        return 0;}

    case WM_LBUTTONUP:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
        int ox=8,oy=8;
        POINT cpt={pt.x-ox,pt.y-oy};

        if(g_dragState==DRAG_FROM_TOOL&&g_dragToolIdx>=0){
            if(cpt.x>=0&&cpt.y>=0&&cpt.x<g_canvasW&&cpt.y<g_canvasH&&g_nCtrl<MAX_CONTROLS){
                DesignCtrl *c=&g_ctrl[g_nCtrl];
                memset(c,0,sizeof(*c));
                c->type=(CtrlType)g_dragToolIdx;
                c->w=CTRL_DEF_W[c->type]; c->h=CTRL_DEF_H[c->type];
                c->x=max(0,min(cpt.x-c->w/2,g_canvasW-c->w));
                c->y=max(0,min(cpt.y-c->h/2,g_canvasH-c->h));
                c->enabled=TRUE; c->visible=TRUE; c->tabstop=TRUE;
                MakeDefaultId(c->type,c->id,sizeof(c->id));
                WideCharToMultiByte(CP_ACP,0,CTRL_NAME[c->type],-1,
                    c->caption,sizeof(c->caption),NULL,NULL);
                g_nCtrl++;
                SelectControl(g_nCtrl-1);
                SetModified(TRUE);
            }
        }
        if(g_dragState==DRAG_MOVE||g_dragState==DRAG_RESIZE) SetModified(TRUE);

        g_dragState=DRAG_NONE; g_dragToolIdx=-1;
        g_dragCtrlIdx=-1; g_dragHandle=-1;
        ReleaseCapture(); InvalidateCanvas();
        return 0;}

    case WM_KEYDOWN:
        if(wp==VK_DELETE) DeleteSelectedControl();
        else if(wp==VK_ESCAPE&&g_dragState==DRAG_FROM_TOOL){
            g_dragState=DRAG_NONE; g_dragToolIdx=-1;
            ReleaseCapture(); InvalidateCanvas();
        }
        return 0;

    case WM_SETCURSOR: return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

/* ─── Properties panel proc ──────────────────────────────────────────────── */
LRESULT CALLBACK PropsWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_COMMAND:
        if(HIWORD(wp)==EN_CHANGE||HIWORD(wp)==BN_CLICKED){
            int id=LOWORD(wp);
            if(id==IDC_GENCODE){ GenerateCode(); }
            else if(id==IDC_HELPBTN){ ShowHelpEditor(); }
            else if(id==IDP_DLGID||id==IDP_DLGCAP){ UpdateDlgFromProps(); }
            else { UpdateCtrlFromProps(); }
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:{
        HDC hdc=(HDC)wp;
        SetBkColor(hdc,RGB(255,255,255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);}
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

/* ─── Layout ─────────────────────────────────────────────────────────────── */
static void Layout(void){
    RECT rc; GetClientRect(g_hwndMain,&rc);
    int w=rc.right,h=rc.bottom;
    int tbW=g_toolboxW,prW=g_propsW;
    int cvW=w-tbW-SPLITTER_W-prW-SPLITTER_W;
    if(cvW<100) cvW=100;
    int x=0;
    MoveWindow(g_hwndToolbox,x,0,tbW,h,TRUE); x+=tbW+SPLITTER_W;
    MoveWindow(g_hwndCanvas, x,0,cvW,h,TRUE); x+=cvW+SPLITTER_W;
    MoveWindow(g_hwndProps,  x,0,prW,h,TRUE);
}

/* ─── Prop panel widget factories ────────────────────────────────────────── */
static HWND MkLabel(HWND p,int x,int y,int w,const wchar_t *t,HFONT hf){
    HWND h=CreateWindowW(L"STATIC",t,WS_CHILD|WS_VISIBLE|SS_RIGHT,
        x,y,w,18,p,NULL,(HINSTANCE)GetWindowLongPtrW(p,GWLP_HINSTANCE),NULL);
    SendMessage(h,WM_SETFONT,(WPARAM)hf,TRUE); return h;
}
static HWND MkEdit(HWND p,int id,int x,int y,int w,HFONT hf){
    HWND h=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,
        x,y,w,20,p,(HMENU)(UINT_PTR)id,(HINSTANCE)GetWindowLongPtrW(p,GWLP_HINSTANCE),NULL);
    SendMessage(h,WM_SETFONT,(WPARAM)hf,TRUE); return h;
}
static HWND MkCheck(HWND p,int id,int x,int y,int w,const wchar_t *t,HFONT hf){
    HWND h=CreateWindowW(L"BUTTON",t,WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,
        x,y,w,20,p,(HMENU)(UINT_PTR)id,(HINSTANCE)GetWindowLongPtrW(p,GWLP_HINSTANCE),NULL);
    SendMessage(h,WM_SETFONT,(WPARAM)hf,TRUE); return h;
}
static HWND MkSect(HWND p,int y,int w,const wchar_t *t,HFONT hf){
    HWND h=CreateWindowW(L"STATIC",t,WS_CHILD|WS_VISIBLE|SS_LEFT,
        6,y,w-12,16,p,NULL,(HINSTANCE)GetWindowLongPtrW(p,GWLP_HINSTANCE),NULL);
    SendMessage(h,WM_SETFONT,(WPARAM)hf,TRUE); return h;
}

/* ─── Main window procedure ──────────────────────────────────────────────── */
LRESULT CALLBACK MainWndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:{
        HINSTANCE hInst=((LPCREATESTRUCT)lp)->hInstance;
        INITCOMMONCONTROLSEX icc={sizeof(icc),
            ICC_WIN95_CLASSES|ICC_BAR_CLASSES|ICC_PROGRESS_CLASS|ICC_TAB_CLASSES};
        InitCommonControlsEx(&icc);

        /* ── Menu bar ── */
        HMENU hMenu=CreateMenu();
        HMENU hFile=CreatePopupMenu();
        AppendMenuW(hFile,MF_STRING,IDM_FILE_NEW,  L"&New\tCtrl+N");
        AppendMenuW(hFile,MF_STRING,IDM_FILE_OPEN, L"&Open…\tCtrl+O");
        AppendMenuW(hFile,MF_SEPARATOR,0,NULL);
        AppendMenuW(hFile,MF_STRING,IDM_FILE_SAVE,  L"&Save\tCtrl+S");
        AppendMenuW(hFile,MF_STRING,IDM_FILE_SAVEAS,L"Save &As…");
        AppendMenuW(hFile,MF_SEPARATOR,0,NULL);
        AppendMenuW(hFile,MF_STRING,IDM_FILE_EXIT, L"E&xit");
        AppendMenuW(hMenu,MF_POPUP,(UINT_PTR)hFile,L"&File");
        SetMenu(hwnd,hMenu);

        /* ── Toolbox ── */
        g_hwndToolbox=CreateWindowW(L"LISTBOX",NULL,
            WS_CHILD|WS_VISIBLE|WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,
            0,0,TOOLBOX_W,100,hwnd,(HMENU)IDC_TOOLBOX,hInst,NULL);
        for(int i=0;i<CT_COUNT;i++)
            SendMessageW(g_hwndToolbox,LB_ADDSTRING,0,(LPARAM)CTRL_NAME[i]);

        /* ── Canvas ── */
        WNDCLASSW wcC={0};
        wcC.lpfnWndProc=CanvasWndProc; wcC.hInstance=hInst;
        wcC.lpszClassName=L"DesignerCanvas"; wcC.hCursor=LoadCursor(NULL,IDC_ARROW);
        RegisterClassW(&wcC);
        g_hwndCanvas=CreateWindowW(L"DesignerCanvas",NULL,
            WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN,
            0,0,400,400,hwnd,(HMENU)IDC_CANVAS,hInst,NULL);

        /* ── Properties ── */
        WNDCLASSW wcP={0};
        wcP.lpfnWndProc=PropsWndProc; wcP.hInstance=hInst;
        wcP.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
        wcP.lpszClassName=L"DesignerProps";
        RegisterClassW(&wcP);
        g_hwndProps=CreateWindowW(L"DesignerProps",NULL,
            WS_CHILD|WS_VISIBLE,0,0,PROPS_W,400,hwnd,(HMENU)IDC_PROPS,hInst,NULL);

        /* Build property widgets */
        HFONT hfB=CreateFontA(13,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
        HFONT hfN=CreateFontA(13,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
        HFONT hfT=CreateFontA(15,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");

        int lw=72,ew=PROPS_W-lw-20,m=6,ex=m+lw+4,row=8;

        /* Title */
        { HWND h=CreateWindowW(L"STATIC",L"Properties",
            WS_CHILD|WS_VISIBLE|SS_CENTER,0,row,PROPS_W,22,g_hwndProps,NULL,hInst,NULL);
          SendMessage(h,WM_SETFONT,(WPARAM)hfT,TRUE); row+=28; }

        /* ── Dialog properties ── */
        CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_ETCHEDHORZ,
            4,row,PROPS_W-8,2,g_hwndProps,NULL,hInst,NULL); row+=6;
        MkSect(g_hwndProps,row,PROPS_W,L"Dialog",hfB); row+=18;

        MkLabel(g_hwndProps,m,row,lw,L"Dialog ID:",hfB);
        hPropDlgId=MkEdit(g_hwndProps,IDP_DLGID,ex,row,ew,hfN); row+=24;

        MkLabel(g_hwndProps,m,row,lw,L"Caption:",hfB);
        hPropDlgCap=MkEdit(g_hwndProps,IDP_DLGCAP,ex,row,ew,hfN); row+=24;

        /* ── Control properties ── */
        CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_ETCHEDHORZ,
            4,row,PROPS_W-8,2,g_hwndProps,NULL,hInst,NULL); row+=6;
        MkSect(g_hwndProps,row,PROPS_W,L"Control",hfB); row+=18;

        MkLabel(g_hwndProps,m,row,lw,L"Control ID:",hfB);
        hPropId=MkEdit(g_hwndProps,IDP_ID,ex,row,ew,hfN); row+=24;

        MkLabel(g_hwndProps,m,row,lw,L"Caption:",hfB);
        hPropCaption=MkEdit(g_hwndProps,IDP_CAPTION,ex,row,ew,hfN); row+=24;

        /* Position & Size */
        CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_ETCHEDHORZ,
            4,row,PROPS_W-8,2,g_hwndProps,NULL,hInst,NULL); row+=6;
        MkSect(g_hwndProps,row,PROPS_W,L"Position && Size (pixels)",hfB); row+=18;

        int hw2=(ew-4)/2;
        MkLabel(g_hwndProps,m,row,lw,L"X:",hfB);
        hPropX=MkEdit(g_hwndProps,IDP_X,ex,row,hw2,hfN);
        MkLabel(g_hwndProps,ex+hw2+4,row,16,L"Y:",hfB);
        hPropY=MkEdit(g_hwndProps,IDP_Y,ex+hw2+22,row,hw2-18,hfN); row+=24;

        MkLabel(g_hwndProps,m,row,lw,L"Width:",hfB);
        hPropW=MkEdit(g_hwndProps,IDP_W,ex,row,hw2,hfN);
        MkLabel(g_hwndProps,ex+hw2+4,row,28,L"Hgt:",hfB);
        hPropH=MkEdit(g_hwndProps,IDP_H,ex+hw2+32,row,hw2-28,hfN); row+=24;

        /* Flags */
        CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_ETCHEDHORZ,
            4,row,PROPS_W-8,2,g_hwndProps,NULL,hInst,NULL); row+=6;
        MkSect(g_hwndProps,row,PROPS_W,L"Flags",hfB); row+=18;

        hPropEnabled=MkCheck(g_hwndProps,IDP_ENABLED,m,row,PROPS_W-m*2,L"Enabled",hfN); row+=22;
        hPropVisible =MkCheck(g_hwndProps,IDP_VISIBLE, m,row,PROPS_W-m*2,L"Visible",hfN); row+=22;
        hPropTabstop =MkCheck(g_hwndProps,IDP_TABSTOP, m,row,PROPS_W-m*2,L"Tab Stop",hfN); row+=28;

        /* Generate code */
        CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_ETCHEDHORZ,
            4,row,PROPS_W-8,2,g_hwndProps,NULL,hInst,NULL); row+=10;
        hBtnGenCode=CreateWindowW(L"BUTTON",L"Generate C Code",
            WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,
            m,row,PROPS_W-m*2,32,g_hwndProps,(HMENU)IDC_GENCODE,hInst,NULL);
        HFONT hfBtn=CreateFontA(14,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
        SendMessage(hBtnGenCode,WM_SETFONT,(WPARAM)hfBtn,TRUE);
        row+=40;

        hBtnHelp=CreateWindowW(L"BUTTON",L"Help (Edit Help.txt)",
            WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
            m,row,PROPS_W-m*2,28,g_hwndProps,(HMENU)IDC_HELPBTN,hInst,NULL);
        HFONT hfHelp=CreateFontA(13,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
        SendMessage(hBtnHelp,WM_SETFONT,(WPARAM)hfHelp,TRUE);

        UpdatePropsFromCtrl();
        UpdateTitleBar();
        Layout();
        return 0;}

    case WM_SIZE:
        Layout();
        return 0;

    case WM_PAINT:{
        PAINTSTRUCT ps;
        HDC hdc=BeginPaint(hwnd,&ps);
        RECT rc; GetClientRect(hwnd,&rc);
        int h2=rc.bottom;
        RECT sr1={g_toolboxW,0,g_toolboxW+SPLITTER_W,h2};
        FillRect(hdc,&sr1,(HBRUSH)(COLOR_3DFACE+1));
        DrawEdge(hdc,&sr1,EDGE_ETCHED,BF_LEFT|BF_RIGHT);
        int rx=rc.right-g_propsW-SPLITTER_W;
        RECT sr2={rx,0,rx+SPLITTER_W,h2};
        FillRect(hdc,&sr2,(HBRUSH)(COLOR_3DFACE+1));
        DrawEdge(hdc,&sr2,EDGE_ETCHED,BF_LEFT|BF_RIGHT);
        EndPaint(hwnd,&ps);
        return 0;}

    case WM_COMMAND:{
        int id=LOWORD(wp);
        if(id==IDM_FILE_NEW){
            if(!PromptSaveIfModified()) break;
            NewProject();
        } else if(id==IDM_FILE_OPEN){
            if(!PromptSaveIfModified()) break;
            OPENFILENAMEW ofn={0};
            wchar_t szFile[MAX_PATH]=L"";
            ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=hwnd;
            ofn.lpstrFile=szFile; ofn.nMaxFile=MAX_PATH;
            ofn.lpstrFilter=L"Resource Scripts (*.rc)\0*.rc\0All Files\0*.*\0";
            ofn.lpstrDefExt=L"rc";
            ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
            if(GetOpenFileNameW(&ofn)) LoadRC(szFile);
            UpdateTitleBar();
        } else if(id==IDM_FILE_SAVE){
            if(g_currentFile[0]) SaveRC(g_currentFile);
            else SendMessage(hwnd,WM_COMMAND,IDM_FILE_SAVEAS,0);
        } else if(id==IDM_FILE_SAVEAS){
            OPENFILENAMEW ofn={0};
            wchar_t szFile[MAX_PATH]=L"dialog.rc";
            if(g_currentFile[0]) wcscpy(szFile,g_currentFile);
            ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=hwnd;
            ofn.lpstrFile=szFile; ofn.nMaxFile=MAX_PATH;
            ofn.lpstrFilter=L"Resource Scripts (*.rc)\0*.rc\0All Files\0*.*\0";
            ofn.lpstrDefExt=L"rc";
            ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
            if(GetSaveFileNameW(&ofn)){ SaveRC(szFile); UpdateTitleBar(); }
        } else if(id==IDM_FILE_EXIT){
            SendMessage(hwnd,WM_CLOSE,0,0);
        } else if(id==IDC_TOOLBOX&&HIWORD(wp)==LBN_DBLCLK){
            int sel=(int)SendMessage(g_hwndToolbox,LB_GETCURSEL,0,0);
            if(sel>=0&&sel<CT_COUNT&&g_nCtrl<MAX_CONTROLS){
                DesignCtrl *c=&g_ctrl[g_nCtrl];
                memset(c,0,sizeof(*c));
                c->type=(CtrlType)sel;
                c->w=CTRL_DEF_W[sel]; c->h=CTRL_DEF_H[sel];
                c->x=max(0,g_canvasW/2-c->w/2); c->y=max(0,g_canvasH/2-c->h/2);
                c->enabled=TRUE; c->visible=TRUE; c->tabstop=TRUE;
                MakeDefaultId(c->type,c->id,sizeof(c->id));
                WideCharToMultiByte(CP_ACP,0,CTRL_NAME[c->type],-1,
                    c->caption,sizeof(c->caption),NULL,NULL);
                g_nCtrl++;
                SelectControl(g_nCtrl-1);
                SetModified(TRUE);
            }
        }
        return 0;}

    /* Keyboard accelerators */
    case WM_KEYDOWN:
        if(GetKeyState(VK_CONTROL)&0x8000){
            if(wp=='N') SendMessage(hwnd,WM_COMMAND,IDM_FILE_NEW,0);
            else if(wp=='O') SendMessage(hwnd,WM_COMMAND,IDM_FILE_OPEN,0);
            else if(wp=='S') SendMessage(hwnd,WM_COMMAND,IDM_FILE_SAVE,0);
        }
        return 0;

    case WM_LBUTTONDOWN:{
        POINT pt={LOWORD(lp),HIWORD(lp)};
        RECT rc2; GetClientRect(hwnd,&rc2);
        int leftSplit=g_toolboxW;
        int rightSplit=rc2.right-g_propsW-SPLITTER_W;
        if(pt.x>=leftSplit&&pt.x<leftSplit+SPLITTER_W){
            g_splitDrag=1; g_splitStartX=pt.x; SetCapture(hwnd);
        } else if(pt.x>=rightSplit&&pt.x<rightSplit+SPLITTER_W){
            g_splitDrag=2; g_splitStartX=pt.x; SetCapture(hwnd);
        }
        return 0;}

    case WM_MOUSEMOVE:
        if(g_splitDrag){
            POINT pt={LOWORD(lp),HIWORD(lp)};
            int dx=pt.x-g_splitStartX; g_splitStartX=pt.x;
            if(g_splitDrag==1) g_toolboxW=max(80,g_toolboxW+dx);
            else               g_propsW  =max(140,g_propsW-dx);
            Layout(); InvalidateRect(hwnd,NULL,TRUE);
            SetCursor(LoadCursor(NULL,IDC_SIZEWE));
        }
        return 0;

    case WM_LBUTTONUP:
        if(g_splitDrag){g_splitDrag=0; ReleaseCapture();}
        return 0;

    case WM_SETCURSOR:{
        POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd,&pt);
        RECT rc3; GetClientRect(hwnd,&rc3);
        int ls=g_toolboxW, rs=rc3.right-g_propsW-SPLITTER_W;
        if((pt.x>=ls&&pt.x<ls+SPLITTER_W)||(pt.x>=rs&&pt.x<rs+SPLITTER_W)){
            SetCursor(LoadCursor(NULL,IDC_SIZEWE)); return TRUE;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);}

    case WM_CLOSE:
        if(!PromptSaveIfModified()) return 0;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

/* ─── Toolbox drag subclass ──────────────────────────────────────────────── */
static WNDPROC g_oldToolboxProc=NULL;

LRESULT CALLBACK ToolboxSubclassProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_LBUTTONDOWN){
        int idx=(int)SendMessage(hwnd,LB_GETCURSEL,0,0);
        if(idx>=0&&idx<CT_COUNT){
            g_dragState=DRAG_FROM_TOOL; g_dragToolIdx=idx;
            POINT pt={LOWORD(lp),HIWORD(lp)};
            ClientToScreen(hwnd,&pt);
            ScreenToClient(g_hwndCanvas,&pt);
            g_ghostPt=pt;
            SetCapture(g_hwndCanvas);
            InvalidateCanvas();
        }
    }
    return CallWindowProcW(g_oldToolboxProc,hwnd,msg,wp,lp);
}

/* ─── WinMain ────────────────────────────────────────────────────────────── */
int WINAPI WinMain(HINSTANCE hInst,HINSTANCE hPrev,LPSTR lpCmd,int nCmdShow){
    (void)hPrev;(void)lpCmd;
    INITCOMMONCONTROLSEX icc={sizeof(icc),
        ICC_WIN95_CLASSES|ICC_BAR_CLASSES|ICC_PROGRESS_CLASS|ICC_TAB_CLASSES};
    InitCommonControlsEx(&icc);

    WNDCLASSW wc={0};
    wc.lpfnWndProc=MainWndProc; wc.hInstance=hInst;
    wc.hbrBackground=(HBRUSH)(COLOR_3DFACE+1);
    wc.lpszClassName=L"Win32Designer";
    wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    wc.hIcon=LoadIcon(NULL,IDI_APPLICATION);
    wc.style=CS_DBLCLKS;
    RegisterClassW(&wc);

    g_hwndMain=CreateWindowW(L"Win32Designer",APP_NAME,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1130,730,
        NULL,NULL,hInst,NULL);

    g_oldToolboxProc=(WNDPROC)SetWindowLongPtrW(g_hwndToolbox,
        GWLP_WNDPROC,(LONG_PTR)ToolboxSubclassProc);

    ShowWindow(g_hwndMain,nCmdShow);
    UpdateWindow(g_hwndMain);

    MSG msg;
    while(GetMessage(&msg,NULL,0,0)){
        /* Handle Ctrl+N/O/S as keyboard messages reaching the main window */
        if(msg.message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)){
            if(msg.wParam=='N'){SendMessage(g_hwndMain,WM_COMMAND,IDM_FILE_NEW,0);continue;}
            if(msg.wParam=='O'){SendMessage(g_hwndMain,WM_COMMAND,IDM_FILE_OPEN,0);continue;}
            if(msg.wParam=='S'){SendMessage(g_hwndMain,WM_COMMAND,IDM_FILE_SAVE,0);continue;}
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
