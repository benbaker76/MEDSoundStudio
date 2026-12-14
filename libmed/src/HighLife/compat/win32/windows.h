// The <windows.h> the discoDSP HighLife sources (third_party/highlife) are
// built against, on every platform (Windows too: libmed/CMakeLists.txt puts
// this folder first on the include path of HighLife's files and of libmed's
// files that include HighLife's headers, and of no others).
//
// It declares what the compiled upstream files name: the handle and struct
// types, and the window / GDI / menu / dialog / critical-section calls of
// HighLife's constructor, editor and window procedures. The editor's calls
// are implemented by libmed (src/HighLife/HighLifeWin32.cpp): a window is a
// pixel surface, a DC draws into a surface or a bitmap (BitBlt, AlphaBlend,
// FillRect, InvertRect, SetPixelV, a rectangular clip), menus are kept as
// item lists and shown by the program (med/HighLifeGui.h), and so are the
// message boxes and file dialogs. HighLife's editor runs unchanged on top.
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "hl_crt.h"

// ---- basic types -----------------------------------------------------------
typedef int BOOL;
typedef unsigned char BYTE;
typedef unsigned char UCHAR;
typedef unsigned short WORD;
typedef uint32_t DWORD;
typedef unsigned int UINT;
typedef int32_t LONG;
typedef intptr_t LONG_PTR;
typedef uintptr_t UINT_PTR;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef void* LPVOID;
typedef void* HANDLE;
typedef char CHAR;
typedef char* LPSTR;
typedef const char* LPCSTR;
typedef DWORD COLORREF;
typedef short SHORT;
typedef uint32_t ULONG;

struct HWND__;    typedef HWND__* HWND;
struct HDC__;     typedef HDC__* HDC;
struct HBITMAP__; typedef HBITMAP__* HBITMAP;
struct HCURSOR__; typedef HCURSOR__* HCURSOR;
struct HMENU__;   typedef HMENU__* HMENU;
struct HINSTANCE__; typedef HINSTANCE__* HINSTANCE;
struct HICON__;   typedef HICON__* HICON;
struct HBRUSH__;  typedef HBRUSH__* HBRUSH;
struct HRGN__;    typedef HRGN__* HRGN;
typedef void* HGDIOBJ;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef NULL
#define NULL 0
#endif
#define WINAPI
#define APIENTRY
#define CALLBACK

#ifndef _MAX_PATH
#define _MAX_PATH 260
#endif
#ifndef MAX_PATH
#define MAX_PATH 260
#endif

#define LOWORD(l) ((WORD)(((uintptr_t)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((uintptr_t)(l)) >> 16) & 0xffff))
#define MAKEINTRESOURCE(i) ((LPSTR)((uintptr_t)((WORD)(i))))
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))
#define GetRValue(rgb) ((BYTE)(rgb))
#define GetGValue(rgb) ((BYTE)(((WORD)(rgb)) >> 8))
#define GetBValue(rgb) ((BYTE)((rgb) >> 16))

struct POINT { LONG x; LONG y; };
struct RECT { LONG left; LONG top; LONG right; LONG bottom; };
struct PAINTSTRUCT { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore; BOOL fIncUpdate; BYTE rgbReserved[32]; };

typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASS {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra; int cbWndExtra; HINSTANCE hInstance;
    HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName; LPCSTR lpszClassName;
};

struct MENUITEMINFO {
    UINT cbSize; UINT fMask; UINT fType; UINT fState; UINT wID; HMENU hSubMenu;
    HBITMAP hbmpChecked; HBITMAP hbmpUnchecked; UINT_PTR dwItemData; LPSTR dwTypeData; UINT cch;
};

struct OPENFILENAME {
    DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance; LPCSTR lpstrFilter; LPSTR lpstrCustomFilter;
    DWORD nMaxCustFilter; DWORD nFilterIndex; LPSTR lpstrFile; DWORD nMaxFile; LPSTR lpstrFileTitle;
    DWORD nMaxFileTitle; LPCSTR lpstrInitialDir; LPCSTR lpstrTitle; DWORD Flags; WORD nFileOffset;
    WORD nFileExtension; LPCSTR lpstrDefExt; LPARAM lCustData; void* lpfnHook; LPCSTR lpTemplateName;
};

struct BLENDFUNCTION { BYTE BlendOp; BYTE BlendFlags; BYTE SourceConstantAlpha; BYTE AlphaFormat; };

// ---- constants -------------------------------------------------------------
#define MB_OK 0x0u
#define MB_OKCANCEL 0x1u
#define MB_YESNOCANCEL 0x3u
#define MB_YESNO 0x4u
#define MB_ICONERROR 0x10u
#define MB_ICONQUESTION 0x20u
#define MB_ICONWARNING 0x30u
#define MB_ICONINFORMATION 0x40u
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7

#define IDC_ARROW MAKEINTRESOURCE(32512)
#define IDC_IBEAM MAKEINTRESOURCE(32513)
#define IDC_SIZENWSE MAKEINTRESOURCE(32642)
#define IDC_SIZEWE MAKEINTRESOURCE(32644)
#define IDC_SIZENS MAKEINTRESOURCE(32645)
#define IDC_SIZEALL MAKEINTRESOURCE(32646)

#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12

#define GWL_USERDATA (-21)
#define GWLP_USERDATA (-21)
#define GWL_HINSTANCE (-6)
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_ERASEBKGND 0x0014
#define WM_COMMAND 0x0111
#define WM_TIMER 0x0113
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WS_CHILD 0x40000000L
#define WS_VISIBLE 0x10000000L
#define SRCCOPY 0x00CC0020u
#define AC_SRC_OVER 0x00
#define AC_SRC_ALPHA 0x01
#define MIIM_STATE 0x1u
#define MIIM_ID 0x2u
#define MIIM_SUBMENU 0x4u
#define MIIM_TYPE 0x10u
#define MFT_STRING 0x0u
#define MFT_SEPARATOR 0x800u
#define MF_STRING 0x0u
#define MF_BYCOMMAND 0x0u
#define MF_BYPOSITION 0x400u
#define MF_SEPARATOR 0x800u
#define MF_CHECKED 0x8u
#define MF_GRAYED 0x1u
#define MF_MENUBARBREAK 0x20u
#define MF_MENUBREAK 0x40u
#define TPM_LEFTALIGN 0x0u
#define OFN_EXPLORER 0x80000u
#define OFN_ALLOWMULTISELECT 0x200u
#define OFN_OVERWRITEPROMPT 0x2u
#define OFN_FILEMUSTEXIST 0x1000u
#define OFN_PATHMUSTEXIST 0x800u

// ---- windows (a window is a pixel surface the program shows) ----------------
unsigned short RegisterClass(const WNDCLASS* wc);
BOOL UnregisterClass(LPCSTR name, HINSTANCE);
HWND CreateWindowEx(DWORD, LPCSTR className, LPCSTR title, DWORD, int x, int y, int w, int h, HWND parent, HMENU,
                    HINSTANCE, LPVOID);
BOOL DestroyWindow(HWND);
BOOL IsWindow(HWND);
LONG_PTR GetWindowLongPtr(HWND, int index);
LONG_PTR GetWindowLong(HWND, int index);
LONG_PTR SetWindowLong(HWND, int index, LONG_PTR value);
LRESULT DefWindowProc(HWND, UINT, WPARAM, LPARAM);
UINT_PTR SetTimer(HWND, UINT_PTR id, UINT ms, void*);
BOOL KillTimer(HWND, UINT_PTR id);
BOOL InvalidateRect(HWND, const RECT*, BOOL);
HDC BeginPaint(HWND, PAINTSTRUCT* ps);
BOOL EndPaint(HWND, const PAINTSTRUCT*);
HDC GetDC(HWND);
int ReleaseDC(HWND, HDC);
// The mouse position GetCursorPos gives is the window's last mouse event
// (screen and client coordinates are the same here).
BOOL GetCursorPos(POINT* p);
inline BOOL ScreenToClient(HWND, POINT*) { return TRUE; }
inline BOOL ClientToScreen(HWND, POINT*) { return TRUE; }
HWND SetCapture(HWND);
BOOL ReleaseCapture();
HCURSOR LoadCursor(HINSTANCE, LPCSTR name);
HCURSOR SetCursor(HCURSOR);
SHORT GetKeyState(int vk);
inline HWND GetForegroundWindow() { return nullptr; }
inline BOOL SetWindowText(HWND, LPCSTR) { return TRUE; }

// ---- GDI ---------------------------------------------------------------------
HBITMAP LoadBitmap(HINSTANCE, LPCSTR name);
HDC CreateCompatibleDC(HDC);
BOOL DeleteDC(HDC);
HGDIOBJ SelectObject(HDC, HGDIOBJ);
BOOL DeleteObject(HGDIOBJ);
BOOL BitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, DWORD rop);
BOOL AlphaBlend(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh, BLENDFUNCTION bf);
HBRUSH CreateSolidBrush(COLORREF);
int FillRect(HDC, const RECT*, HBRUSH);
BOOL InvertRect(HDC, const RECT*);
BOOL SetPixelV(HDC, int x, int y, COLORREF);
HRGN CreateRectRgn(int left, int top, int right, int bottom);
int SelectClipRgn(HDC, HRGN);

// ---- menus (shown by the program: med/HighLifeGui.h) ---------------------------
HMENU CreatePopupMenu();
BOOL DestroyMenu(HMENU);
BOOL InsertMenuItem(HMENU, UINT item, BOOL byPosition, const MENUITEMINFO*);
BOOL ModifyMenu(HMENU, UINT position, UINT flags, UINT_PTR newId, LPCSTR text);
BOOL CheckMenuRadioItem(HMENU, UINT first, UINT last, UINT check, UINT flags);
BOOL TrackPopupMenu(HMENU, UINT flags, int x, int y, int, HWND, const RECT*);

// ---- dialogs ---------------------------------------------------------------------
// A question (MB_YESNO ...) the user has not answered yet ends the window
// message it was asked in; the program asks it, then sends the message
// again with the answer ready (HighLifeWin32.cpp, "Questions"). A notice
// (MB_OK) is shown and answers IDOK at once.
int MessageBox(HWND, LPCSTR text, LPCSTR caption, UINT type);
inline BOOL GetOpenFileName(OPENFILENAME*) { return FALSE; }   // CDDSPGuiFileDialog is libmed's
inline BOOL GetSaveFileName(OPENFILENAME*) { return FALSE; }

// ---- files -------------------------------------------------------------------------
BOOL CreateDirectory(LPCSTR, void*);
BOOL SetCurrentDirectory(LPCSTR);
inline BOOL DeleteFile(LPCSTR path) { return std::remove(path) == 0; }

// ---- critical sections: never entered (MED built crs_lock / crs_unlock,
// 0x40E0F0 / 0x40E100, empty; libmed does the same in HighLifeStubs.cpp) ----
struct CRITICAL_SECTION { int unused; };
inline void InitializeCriticalSection(CRITICAL_SECTION*) {}
inline void DeleteCriticalSection(CRITICAL_SECTION*) {}
inline void EnterCriticalSection(CRITICAL_SECTION*) {}
inline void LeaveCriticalSection(CRITICAL_SECTION*) {}
