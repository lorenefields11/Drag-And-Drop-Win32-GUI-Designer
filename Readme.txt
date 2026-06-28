The purpose of this project is to create a Win32 Gui Designer.  The code can be used anyway you want, but it has no guarantees of any kind.
Everything is included in one .c file that can be compiled with minGW64 version 16.1.0 with the following:

   gcc -o designer.exe main.c -lgdi32 -lcomctl32 -lcomdlg32 -mwindows

Once the user has an acceptable design, the GUI designer can generate .c code that can be included in the user's .c program. Any work
in progress, he can save to a .rc format file Visual Studio compatible that can be reloaded at a later date.  The program is running but it
needs to be tested.

The program has a button to create and edit and update a Help.txt file

The program has 2415 code lines organized as follows:

1 — File Header & Includes	1–26	#define UNICODE, headers
2 — Constants & IDs	27–98	All #define constants, state codes, handle indices, child IDs, menu IDs
3 — DLU ↔ Pixel Conversion	99–115	px_to_dlux/y, dlux/y_to_px
4 — Data Types & Structures	116–169	CtrlType enum, CTRL_NAME/CLASS/DEF_W/H arrays, DesignCtrl struct
5 — Symbol Table	170–215	Symbol typedef, g_sym[], sym_clear/add/resolve
6 — Global Application State	216–275	All static globals: HWNDs, control array, canvas size, drag state, splitters, property HWNDs
7 — Forward Declarations	276–331	All prototypes, grouped by role
8 — Project Management	332–418	InvalidateCanvas, SetModified, UpdateTitleBar, MakeDefaultId, NewProject, PromptSaveIfModified
9 — Hit-Testing & Selection	419–490	CtrlContainsPoint, GetHandleRect, HitTestHandle/Controls, SelectControl, DeleteSelectedControl
10 — Property Panel Data Binding	491–573	UpdatePropsFromCtrl, UpdateCtrlFromProps, UpdateDlgFromProps
11 — RC File I/O	574–1196	WriteRCCtrl, SaveRC, tokenizer helpers (sk/rdtok/rdstr/skcomma/rdint/rdcoord), LoadRC
12 — C Code Generator	1197–1459	GetCtrlStyle, StyleToStr, GenerateCode
13 — Help Editor	1460–1750	GetHelpFilePath, HelpLoad, HelpSave, HelpWndProc, ShowHelpEditor
14 — Canvas Renderer — GDI	1751–1957	DrawHandle, DrawControl, DrawCanvas
15 — Canvas Window Procedure	1958–2030	CanvasWndProc (paint, mouse drag, keyboard)
16 — Props Panel + Widget Factories	2031–2180	PropsWndProc, MkLabel/Edit/Check/Sect
17 — Main Window + Toolbox Subclass	2181–2361	Layout, MainWndProc, ToolboxSubclassProc
18 — Entry Point	2362–2415	WinMain
