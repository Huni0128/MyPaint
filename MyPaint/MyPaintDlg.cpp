#include "pch.h"
#include "MyPaint.h"
#include "MyPaintDlg.h"
#include "ResizeDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
const int kDefaultWidth = 960;
const int kDefaultHeight = 600;

const TCHAR kOpenFilter[] =
    _T("이미지 파일 (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff)|*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff|")
    _T("모든 파일 (*.*)|*.*||");

const TCHAR kSaveFilter[] =
    _T("PNG (*.png)|*.png|JPEG (*.jpg;*.jpeg)|*.jpg;*.jpeg|BMP (*.bmp)|*.bmp|GIF (*.gif)|*.gif|TIFF (*.tif;*.tiff)|*.tif;*.tiff||");

// 저장 필터 순서와 같은 기본 확장자
LPCTSTR kSaveExtensions[] = { _T(".png"), _T(".jpg"), _T(".bmp"), _T(".gif"), _T(".tif") };

bool HasImageExtension(const CString& path)
{
    CString ext = PathFindExtension(path);
    ext.MakeLower();
    for (LPCTSTR known : { _T(".png"), _T(".jpg"), _T(".jpeg"), _T(".bmp"), _T(".gif"), _T(".tif"), _T(".tiff") })
    {
        if (ext == known)
            return true;
    }
    return false;
}

// 이미지 회전/대칭 명령이면 해당 변환, 아니면(색 반전) 없음
std::optional<FlipRotate> ToFlipRotate(UINT nID)
{
    switch (nID)
    {
    case IDM_ROTATE_RIGHT: return FlipRotate::RotateRight;
    case IDM_ROTATE_LEFT:  return FlipRotate::RotateLeft;
    case IDM_ROTATE_180:   return FlipRotate::Rotate180;
    case IDM_FLIP_H:       return FlipRotate::FlipHorizontal;
    case IDM_FLIP_V:       return FlipRotate::FlipVertical;
    default:               return std::nullopt;
    }
}
}

BEGIN_MESSAGE_MAP(CMyPaintDlg, CDialog)
    ON_WM_SIZE()
    ON_WM_GETMINMAXINFO()
    ON_WM_DESTROY()
    ON_WM_INITMENUPOPUP()
    ON_WM_DROPFILES()
    ON_WM_CLIPBOARDUPDATE()
    ON_MESSAGE(WM_DPICHANGED, &CMyPaintDlg::OnDpiChanged)
    ON_MESSAGE(WM_APP_REFRESH, &CMyPaintDlg::OnAppRefresh)
    ON_MESSAGE(WM_APP_PALETTE, &CMyPaintDlg::OnPalettePick)

    ON_COMMAND(IDM_FILE_NEW, &CMyPaintDlg::OnFileNew)
    ON_COMMAND(IDM_FILE_OPEN, &CMyPaintDlg::OnFileOpen)
    ON_COMMAND(IDM_FILE_SAVE, &CMyPaintDlg::OnFileSave)
    ON_COMMAND(IDM_FILE_SAVE_AS, &CMyPaintDlg::OnFileSaveAs)
    ON_COMMAND(IDM_FILE_EXIT, &CMyPaintDlg::OnFileExit)

    ON_COMMAND(IDM_EDIT_UNDO, &CMyPaintDlg::OnEditUndo)
    ON_COMMAND(IDM_EDIT_REDO, &CMyPaintDlg::OnEditRedo)
    ON_COMMAND(IDM_EDIT_CUT, &CMyPaintDlg::OnEditCut)
    ON_COMMAND(IDM_EDIT_COPY, &CMyPaintDlg::OnEditCopy)
    ON_COMMAND(IDM_EDIT_PASTE, &CMyPaintDlg::OnEditPaste)
    ON_COMMAND(IDM_EDIT_DELETE, &CMyPaintDlg::OnEditDelete)
    ON_COMMAND(IDM_EDIT_SELECT_ALL, &CMyPaintDlg::OnEditSelectAll)

    ON_COMMAND(IDM_IMAGE_CROP, &CMyPaintDlg::OnImageCrop)
    ON_COMMAND(IDM_IMAGE_RESIZE, &CMyPaintDlg::OnImageResize)
    ON_COMMAND_RANGE(IDM_ROTATE_RIGHT, IDM_IMAGE_INVERT, &CMyPaintDlg::OnImageTransform)
    ON_COMMAND_RANGE(IDM_OBJECT_MERGE_ALL, IDM_OBJECT_FLIP_V, &CMyPaintDlg::OnObjectCommand)

    ON_COMMAND_RANGE(IDM_TOOL_SELECT, IDM_TOOL_MAGNIFIER, &CMyPaintDlg::OnToolCommand)
    ON_COMMAND_RANGE(IDM_BRUSH_FIRST, IDM_BRUSH_FIRST + static_cast<int>(BrushKind::Count) - 1, &CMyPaintDlg::OnBrushCommand)
    ON_COMMAND_RANGE(IDM_SHAPE_FIRST, IDM_SHAPE_FIRST + static_cast<int>(ShapeKind::Count) - 1, &CMyPaintDlg::OnShapeCommand)
    ON_COMMAND_RANGE(IDM_SIZE_FIRST, IDM_SIZE_FIRST + kSizeCount - 1, &CMyPaintDlg::OnSizeCommand)
    ON_COMMAND_RANGE(IDM_OUTLINE_NONE, IDM_FILL_SOLID, &CMyPaintDlg::OnOutlineFillCommand)
    ON_COMMAND_RANGE(IDM_COLOR1, IDM_COLOR2, &CMyPaintDlg::OnColorSlot)
    ON_COMMAND(IDM_SWAP_COLORS, &CMyPaintDlg::OnSwapColors)
    ON_COMMAND(IDM_EDIT_COLORS, &CMyPaintDlg::OnEditColors)
    ON_COMMAND(IDM_TEXT_FONT, &CMyPaintDlg::OnTextFont)

    ON_COMMAND(IDM_VIEW_ZOOM_IN, &CMyPaintDlg::OnZoomIn)
    ON_COMMAND(IDM_VIEW_ZOOM_OUT, &CMyPaintDlg::OnZoomOut)
    ON_COMMAND(IDM_VIEW_ZOOM_100, &CMyPaintDlg::OnZoom100)
    ON_COMMAND(IDM_VIEW_ZOOM_FIT, &CMyPaintDlg::OnZoomFit)
    ON_COMMAND(IDM_VIEW_GRID, &CMyPaintDlg::OnViewGrid)
    ON_COMMAND(IDM_HELP_ABOUT, &CMyPaintDlg::OnHelpAbout)
END_MESSAGE_MAP()

CMyPaintDlg::CMyPaintDlg(CWnd* pParent) : CDialog(IDD_MYPAINT_DIALOG, pParent)
{
}

CMyPaintDlg::~CMyPaintDlg()
{
    if (m_iconBig)
        DestroyIcon(m_iconBig);
    if (m_iconSmall)
        DestroyIcon(m_iconSmall);
}

BOOL CMyPaintDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    m_dpi = static_cast<int>(GetDpiForWindow(m_hWnd));
    if (m_dpi <= 0)
        m_dpi = 96;

    m_iconBig = CreateAppIcon(GetSystemMetrics(SM_CXICON));
    m_iconSmall = CreateAppIcon(GetSystemMetrics(SM_CXSMICON));
    SetIcon(m_iconBig, TRUE);
    SetIcon(m_iconSmall, FALSE);

    m_accel = ::LoadAccelerators(AfxGetResourceHandle(), MAKEINTRESOURCE(IDR_ACCEL));

    m_ribbon.Create(this, IDC_RIBBON, &m_state);
    m_ribbon.SetQueries([this](UINT id) { return IsCommandEnabled(id); },
                        [this](UINT id) { return IsCommandChecked(id); });
    m_canvas.Create(this, IDC_CANVAS, &m_doc, &m_state);
    m_status.Create(this, IDC_STATUS);
    ApplyDpi();

    // 작업 영역에 맞춰 창 크기를 정하고 가운데에 놓는다.
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfo(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &mi);
    const CRect work(mi.rcWork);
    const int w = (std::min)(S(1260), work.Width() - S(40));
    const int h = (std::min)(S(820), work.Height() - S(40));
    SetWindowPos(nullptr, work.left + (work.Width() - w) / 2, work.top + (work.Height() - h) / 2, w, h,
        SWP_NOZORDER | SWP_NOACTIVATE);

    DragAcceptFiles(TRUE);
    AddClipboardFormatListener(m_hWnd);

    // 명령줄로 받은 파일 열기 (예: 이미지를 exe에 끌어다 놓은 경우)
    if (__argc > 1 && !OpenFile(__targv[1]))
        m_doc.NewImage(kDefaultWidth, kDefaultHeight);

    LayoutChildren();
    Refresh(kRefreshAll);
    m_canvas.SetFocus();
    return FALSE;   // 포커스를 직접 지정했다.
}

void CMyPaintDlg::OnDestroy()
{
    RemoveClipboardFormatListener(m_hWnd);
    CDialog::OnDestroy();
}

// ---------------------------------------------------------------------------
// 배치, 갱신

void CMyPaintDlg::ApplyDpi()
{
    m_ribbon.SetDpi(m_dpi);
    m_canvas.SetDpi(m_dpi);
    m_status.SetDpi(m_dpi);
    LayoutChildren();
}

void CMyPaintDlg::LayoutChildren()
{
    if (!m_ribbon.GetSafeHwnd() || !m_canvas.GetSafeHwnd() || !m_status.GetSafeHwnd())
        return;

    CRect client;
    GetClientRect(&client);
    const int ribbonH = m_ribbon.GetIdealHeight();
    const int statusH = m_status.GetIdealHeight();
    const int canvasH = (std::max)(0, client.Height() - ribbonH - statusH);

    m_ribbon.MoveWindow(0, 0, client.Width(), ribbonH);
    m_canvas.MoveWindow(0, ribbonH, client.Width(), canvasH);
    m_status.MoveWindow(0, ribbonH + canvasH, client.Width(), statusH);
}

void CMyPaintDlg::OnSize(UINT nType, int cx, int cy)
{
    CDialog::OnSize(nType, cx, cy);
    LayoutChildren();
}

void CMyPaintDlg::OnGetMinMaxInfo(MINMAXINFO* lpMMI)
{
    lpMMI->ptMinTrackSize.x = S(640);
    lpMMI->ptMinTrackSize.y = S(480);
    CDialog::OnGetMinMaxInfo(lpMMI);
}

LRESULT CMyPaintDlg::OnDpiChanged(WPARAM wParam, LPARAM lParam)
{
    m_dpi = LOWORD(wParam);
    ApplyDpi();
    const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
    SetWindowPos(nullptr, suggested->left, suggested->top,
        suggested->right - suggested->left, suggested->bottom - suggested->top,
        SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
}

LRESULT CMyPaintDlg::OnAppRefresh(WPARAM wParam, LPARAM /*lParam*/)
{
    Refresh(wParam);
    return 0;
}

void CMyPaintDlg::Refresh(WPARAM flags)
{
    if (flags & kRefreshStatus)
        UpdateStatus();
    if (flags & kRefreshRibbon)
        m_ribbon.Invalidate(FALSE);
    if (flags & kRefreshTitle)
        UpdateTitle();
}

void CMyPaintDlg::UpdateTitle()
{
    CString title;
    title.Format(_T("%s%s - MyPaint"), m_doc.IsModified() ? _T("*") : _T(""), m_doc.DisplayName().GetString());
    CString current;
    GetWindowText(current);
    if (current != title)
        SetWindowText(title);
}

void CMyPaintDlg::UpdateStatus()
{
    CStatusPanel::Info info;
    info.hasCursor = m_canvas.GetCursorImagePos(info.cursor);
    info.hasSelection = m_canvas.GetSelectionSize(info.selection);
    info.canvas = CSize(m_doc.Width(), m_doc.Height());
    info.zoom = m_state.zoom;
    m_status.SetInfo(info);
}

// ---------------------------------------------------------------------------
// 키보드, 메뉴 상태

BOOL CMyPaintDlg::PreTranslateMessage(MSG* pMsg)
{
    if (pMsg->message == WM_KEYDOWN || pMsg->message == WM_SYSKEYDOWN)
    {
        // Esc, Enter가 대화 상자를 닫지 않도록 가로챈다.
        if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_ESCAPE)
        {
            m_canvas.CancelInteraction();
            return TRUE;
        }

        // 텍스트를 입력하는 중에는 편집 상자가 단축키(Ctrl+C 등)를 직접 처리한다.
        if (!m_canvas.IsTextEditFocused())
        {
            if (m_accel && ::TranslateAccelerator(m_hWnd, m_accel, pMsg))
                return TRUE;
            if (pMsg->wParam == VK_RETURN)
                return TRUE;
        }
    }
    return CDialog::PreTranslateMessage(pMsg);
}

void CMyPaintDlg::OnOK()
{
    // Enter로 창이 닫히지 않게 한다.
}

void CMyPaintDlg::OnCancel()
{
    // 닫기 버튼, Alt+F4
    m_canvas.CommitPending();
    if (ConfirmDiscard())
        EndDialog(IDCANCEL);
}

void CMyPaintDlg::OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu)
{
    CDialog::OnInitMenuPopup(pPopupMenu, nIndex, bSysMenu);
    if (bSysMenu)
        return;

    // 대화 상자는 ON_UPDATE_COMMAND_UI가 자동으로 동작하지 않으므로 직접 갱신한다.
    for (int i = 0; i < pPopupMenu->GetMenuItemCount(); ++i)
    {
        const UINT id = pPopupMenu->GetMenuItemID(i);
        if (id == 0 || id == static_cast<UINT>(-1))
            continue;
        pPopupMenu->EnableMenuItem(id, MF_BYCOMMAND | (IsCommandEnabled(id) ? MF_ENABLED : MF_GRAYED));
        pPopupMenu->CheckMenuItem(id, MF_BYCOMMAND | (IsCommandChecked(id) ? MF_CHECKED : MF_UNCHECKED));
    }
}

bool CMyPaintDlg::IsCommandEnabled(UINT id) const
{
    switch (id)
    {
    case IDM_EDIT_UNDO:
        return m_doc.CanUndo() || m_canvas.IsTextEditing();
    case IDM_EDIT_REDO:
        return m_doc.CanRedo();
    case IDM_EDIT_DELETE:
        return m_canvas.HasSelection() || m_canvas.HasObjectSelection();
    case IDM_OBJECT_MERGE_ALL:
        return m_canvas.HasObjects();
    case IDM_OBJECT_MERGE_SELECTED:
        return m_canvas.HasObjectSelection();
    case IDM_OBJECT_TO_FRONT:
        return m_canvas.CanBringSelectedObjectToFront();
    case IDM_OBJECT_TO_BACK:
        return m_canvas.CanSendSelectedObjectToBack();
    case IDM_OBJECT_ROTATE_RIGHT:
    case IDM_OBJECT_ROTATE_LEFT:
    case IDM_OBJECT_ROTATE_180:
    case IDM_OBJECT_FLIP_H:
    case IDM_OBJECT_FLIP_V:
        return m_canvas.HasObjectSelection();
    case IDM_EDIT_CUT:
    case IDM_EDIT_COPY:
    case IDM_IMAGE_CROP:
        return m_canvas.HasSelection();
    case IDM_EDIT_PASTE:
        return ImageOps::ClipboardHasImage();
    default:
        return true;
    }
}

bool CMyPaintDlg::IsCommandChecked(UINT id) const
{
    if (id >= IDM_TOOL_SELECT && id <= IDM_TOOL_MAGNIFIER)
        return m_state.tool == static_cast<Tool>(id - IDM_TOOL_SELECT);
    if (id >= IDM_SHAPE_FIRST && id < IDM_SHAPE_FIRST + static_cast<UINT>(ShapeKind::Count))
        return m_state.tool == Tool::Shape && m_state.shape == static_cast<ShapeKind>(id - IDM_SHAPE_FIRST);

    switch (id)
    {
    case IDM_DD_BRUSH:  return m_state.tool == Tool::Brush;
    case IDM_COLOR1:    return m_state.activeColor == 1;
    case IDM_COLOR2:    return m_state.activeColor == 2;
    case IDM_VIEW_GRID: return m_state.showGrid;
    default:            return false;
    }
}

// ---------------------------------------------------------------------------
// 파일

bool CMyPaintDlg::ConfirmDiscard()
{
    if (!m_doc.IsModified())
        return true;

    CString message;
    message.Format(_T("변경 내용을 '%s'에 저장하시겠습니까?"), m_doc.DisplayName().GetString());
    switch (AfxMessageBox(message, MB_YESNOCANCEL | MB_ICONQUESTION))
    {
    case IDYES:
        OnFileSave();
        return !m_doc.IsModified();   // 저장을 취소했거나 실패했으면 계속 머문다.
    case IDNO:
        return true;
    default:
        return false;
    }
}

bool CMyPaintDlg::OpenFile(const CString& path)
{
    CString error;
    if (!m_doc.Open(path, error))
    {
        AfxMessageBox(error, MB_ICONERROR);
        return false;
    }
    m_canvas.OnDocumentChanged(true);
    Refresh(kRefreshAll);
    return true;
}

bool CMyPaintDlg::SaveTo(const CString& path)
{
    CWaitCursor wait;
    if (!m_doc.Save(path))
    {
        AfxMessageBox(_T("파일을 저장하지 못했습니다. 경로와 쓰기 권한을 확인해 주세요."), MB_ICONERROR);
        return false;
    }
    Refresh(kRefreshTitle);
    return true;
}

void CMyPaintDlg::OnFileNew()
{
    m_canvas.CommitPending();
    if (!ConfirmDiscard())
        return;
    m_doc.NewImage(kDefaultWidth, kDefaultHeight);
    m_canvas.OnDocumentChanged(true);
    Refresh(kRefreshAll);
}

void CMyPaintDlg::OnFileOpen()
{
    m_canvas.CommitPending();
    if (!ConfirmDiscard())
        return;

    CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, kOpenFilter, this);
    if (dlg.DoModal() == IDOK)
        OpenFile(dlg.GetPathName());
}

void CMyPaintDlg::OnFileSave()
{
    m_canvas.CommitPending();
    if (m_doc.Path().IsEmpty())
        OnFileSaveAs();
    else
        SaveTo(m_doc.Path());
}

void CMyPaintDlg::OnFileSaveAs()
{
    m_canvas.CommitPending();

    CString name = m_doc.Path().IsEmpty() ? CString(_T("제목 없음.png")) : CString(PathFindFileName(m_doc.Path()));
    CFileDialog dlg(FALSE, _T("png"), name, OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY, kSaveFilter, this);
    if (dlg.DoModal() != IDOK)
        return;

    CString path = dlg.GetPathName();
    if (!HasImageExtension(path))
    {
        // 확장자가 없으면 고른 형식의 확장자를 붙인다.
        const DWORD index = dlg.m_ofn.nFilterIndex;
        const size_t count = sizeof(kSaveExtensions) / sizeof(kSaveExtensions[0]);
        path += kSaveExtensions[(index >= 1 && index <= count) ? index - 1 : 0];
    }
    SaveTo(path);
}

void CMyPaintDlg::OnFileExit()
{
    OnCancel();
}

void CMyPaintDlg::OnDropFiles(HDROP hDropInfo)
{
    TCHAR path[MAX_PATH] = {};
    const bool ok = DragQueryFile(hDropInfo, 0, path, MAX_PATH) > 0;
    DragFinish(hDropInfo);
    if (!ok)
        return;

    m_canvas.CommitPending();
    if (ConfirmDiscard())
        OpenFile(path);
}

// ---------------------------------------------------------------------------
// 편집

void CMyPaintDlg::OnEditUndo()
{
    if (m_canvas.IsTextEditing())
    {
        m_canvas.CancelText();   // 아직 확정하지 않은 글자를 버린다.
        return;
    }
    // 떠 있는 선택 영역은 확정하지 않고 버린다. 들어 올리기 직전 기록으로 돌아간다.
    m_canvas.ClearSelection(false);
    m_doc.Undo();
    m_canvas.OnDocumentChanged(false);
    Refresh(kRefreshAll);
}

void CMyPaintDlg::OnEditRedo()
{
    m_canvas.CommitPending();
    m_doc.Redo();
    m_canvas.OnDocumentChanged(false);
    Refresh(kRefreshAll);
}

void CMyPaintDlg::OnEditCut()
{
    if (m_canvas.CopySelection())
        m_canvas.DeleteSelection();
}

void CMyPaintDlg::OnEditCopy()
{
    m_canvas.CopySelection();
}

void CMyPaintDlg::OnEditPaste()
{
    ImageOps::ImagePtr image = ImageOps::PasteFromClipboard(m_hWnd);
    if (!image)
        return;
    SetTool(Tool::Select);
    m_canvas.PasteImage(std::move(image));
}

void CMyPaintDlg::OnEditDelete()
{
    m_canvas.DeleteSelection();
}

void CMyPaintDlg::OnEditSelectAll()
{
    SetTool(Tool::Select);
    m_canvas.SelectAll();
}

void CMyPaintDlg::OnClipboardUpdate()
{
    m_ribbon.Invalidate(FALSE);   // 붙여넣기 버튼 활성 상태
}

// ---------------------------------------------------------------------------
// 이미지

void CMyPaintDlg::OnImageCrop()
{
    m_canvas.CommitText();
    m_canvas.CropToSelection();
    Refresh(kRefreshAll);
}

void CMyPaintDlg::OnImageResize()
{
    m_canvas.CommitPending();
    CResizeDlg dlg(m_doc.Width(), m_doc.Height(), this);
    if (dlg.DoModal() != IDOK)
        return;
    if (dlg.NewWidth() == m_doc.Width() && dlg.NewHeight() == m_doc.Height())
        return;

    CWaitCursor wait;
    const int width = dlg.NewWidth();
    const int height = dlg.NewHeight();
    if (!TransformWholeImage([=](CImage& image) { return ImageOps::Resample(image, width, height); }))
    {
        AfxMessageBox(_T("메모리가 부족해 크기를 바꾸지 못했습니다."), MB_ICONERROR);
        return;
    }
    Refresh(kRefreshAll);
}

bool CMyPaintDlg::TransformWholeImage(const std::function<ImageOps::ImagePtr(CImage&)>& transform)
{
    // 객체는 이미지 좌표에 남아 있으므로 비트맵만 바꾸면 어긋난다. 먼저 모두 굳힌다.
    // 굳히기와 변환이 같은 기록에 들어가므로 실행 취소 한 번에 객체까지 돌아온다.
    m_doc.PushUndo();
    m_doc.MergeObjects(m_doc.ObjectIds());
    ImageOps::ImagePtr result = transform(m_doc.Image());
    if (!result)
    {
        m_doc.DiscardLastUndo();
        return false;
    }
    m_doc.ReplaceImage(std::move(result));
    m_canvas.OnDocumentChanged(false);
    return true;
}

void CMyPaintDlg::OnImageTransform(UINT nID)
{
    // 회전, 대칭, 색 반전. 선택 영역이 있으면 선택 영역에만 적용한다.
    auto transform = [nID](CImage& source) -> ImageOps::ImagePtr
    {
        switch (nID)
        {
        case IDM_ROTATE_RIGHT: return ImageOps::Rotate90(source, true);
        case IDM_ROTATE_LEFT:  return ImageOps::Rotate90(source, false);
        default: break;
        }

        ImageOps::ImagePtr copy = ImageOps::Clone(source);
        if (!copy)
            return nullptr;
        switch (nID)
        {
        case IDM_ROTATE_180:
            ImageOps::FlipHorizontal(*copy);
            ImageOps::FlipVertical(*copy);
            break;
        case IDM_FLIP_H:       ImageOps::FlipHorizontal(*copy); break;
        case IDM_FLIP_V:       ImageOps::FlipVertical(*copy); break;
        case IDM_IMAGE_INVERT: ImageOps::Invert(*copy); break;
        default: break;
        }
        return copy;
    };

    m_canvas.CommitText();
    if (m_canvas.HasSelection())
    {
        if (CImage* floating = m_canvas.LiftSelection())
            m_canvas.ReplaceFloating(transform(*floating));
    }
    else
    {
        CWaitCursor wait;
        // 회전/대칭은 객체가 따라 움직이고, 색 반전은 객체를 굳힌 뒤 반전한다.
        const std::optional<FlipRotate> op = ToFlipRotate(nID);
        const bool done = op ? FlipRotateWholeImage(*op, transform) : TransformWholeImage(transform);
        if (!done)
            return;
    }
    Refresh(kRefreshAll);
}

bool CMyPaintDlg::FlipRotateWholeImage(FlipRotate op, const std::function<ImageOps::ImagePtr(CImage&)>& transform)
{
    ImageOps::ImagePtr result = transform(m_doc.Image());
    if (!result)
        return false;
    const CSize frame(m_doc.Width(), m_doc.Height());
    m_doc.PushUndo();
    m_doc.TransformObjects(op, frame);
    m_doc.ReplaceImage(std::move(result));
    m_canvas.OnDocumentChanged(false);   // 객체 선택은 유지되고, 손잡이는 옮긴 자리에 그려진다.
    return true;
}

void CMyPaintDlg::OnObjectCommand(UINT nID)
{
    // 진행 중인 드래그, 텍스트 편집, 떠 있는 선택 영역을 먼저 확정한다. (객체 선택은 유지된다)
    m_canvas.CommitPending();
    switch (nID)
    {
    case IDM_OBJECT_MERGE_ALL:      m_canvas.MergeAllObjects(); break;
    case IDM_OBJECT_MERGE_SELECTED: m_canvas.MergeSelectedObject(); break;
    case IDM_OBJECT_TO_FRONT:       m_canvas.BringSelectedObjectToFront(); break;
    case IDM_OBJECT_TO_BACK:        m_canvas.SendSelectedObjectToBack(); break;
    case IDM_OBJECT_ROTATE_RIGHT:   m_canvas.TransformSelectedObject(FlipRotate::RotateRight); break;
    case IDM_OBJECT_ROTATE_LEFT:    m_canvas.TransformSelectedObject(FlipRotate::RotateLeft); break;
    case IDM_OBJECT_ROTATE_180:     m_canvas.TransformSelectedObject(FlipRotate::Rotate180); break;
    case IDM_OBJECT_FLIP_H:         m_canvas.TransformSelectedObject(FlipRotate::FlipHorizontal); break;
    case IDM_OBJECT_FLIP_V:         m_canvas.TransformSelectedObject(FlipRotate::FlipVertical); break;
    default: break;
    }
}

// ---------------------------------------------------------------------------
// 도구, 색

void CMyPaintDlg::SetTool(Tool tool)
{
    m_canvas.CommitPending();
    if (tool == Tool::Picker && m_state.tool != Tool::Picker)
        m_state.prevTool = m_state.tool;
    m_state.tool = tool;
    m_canvas.OnToolChanged();
    Refresh(kRefreshAll);
}

void CMyPaintDlg::OnToolCommand(UINT nID)
{
    SetTool(static_cast<Tool>(nID - IDM_TOOL_SELECT));
}

void CMyPaintDlg::OnBrushCommand(UINT nID)
{
    m_state.brush = static_cast<BrushKind>(nID - IDM_BRUSH_FIRST);
    SetTool(Tool::Brush);
}

void CMyPaintDlg::OnShapeCommand(UINT nID)
{
    m_state.shape = static_cast<ShapeKind>(nID - IDM_SHAPE_FIRST);
    SetTool(Tool::Shape);
}

void CMyPaintDlg::OnSizeCommand(UINT nID)
{
    m_state.sizeIndex = static_cast<int>(nID - IDM_SIZE_FIRST);
    m_canvas.OnStateChanged();
    m_canvas.ApplyStateToSelectedObject(StyleProperty::Width);
    Refresh(kRefreshRibbon);
}

void CMyPaintDlg::OnOutlineFillCommand(UINT nID)
{
    switch (nID)
    {
    case IDM_OUTLINE_NONE:
        m_state.outline = false;
        m_state.fill = true;   // 둘 다 없으면 아무것도 그려지지 않으므로 채우기를 켠다.
        break;
    case IDM_OUTLINE_SOLID: m_state.outline = true; break;
    case IDM_FILL_NONE:
        m_state.fill = false;
        m_state.outline = true;
        break;
    case IDM_FILL_SOLID:    m_state.fill = true; break;
    default: break;
    }
    m_canvas.ApplyStateToSelectedObject(StyleProperty::OutlineFill);
    Refresh(kRefreshRibbon);
}

void CMyPaintDlg::OnColorSlot(UINT nID)
{
    m_state.activeColor = (nID == IDM_COLOR1) ? 1 : 2;
    Refresh(kRefreshRibbon);
}

LRESULT CMyPaintDlg::OnPalettePick(WPARAM wParam, LPARAM lParam)
{
    const COLORREF color = static_cast<COLORREF>(wParam);
    if (lParam)
        m_state.color2 = color;
    else
        m_state.ActiveColor() = color;
    m_canvas.OnStateChanged();
    // 오른쪽 클릭은 항상 색 2, 왼쪽 클릭은 지금 고른 색 칸
    m_canvas.ApplyStateToSelectedObject(lParam ? StyleProperty::Color2 : ActiveColorProperty());
    Refresh(kRefreshRibbon);
    return 0;
}

StyleProperty CMyPaintDlg::ActiveColorProperty() const
{
    return m_state.activeColor == 1 ? StyleProperty::Color1 : StyleProperty::Color2;
}

void CMyPaintDlg::OnSwapColors()
{
    std::swap(m_state.color1, m_state.color2);
    m_canvas.OnStateChanged();
    Refresh(kRefreshRibbon);
}

void CMyPaintDlg::AddCustomColor(COLORREF color)
{
    // 맨 앞에 넣고, 이미 있던 같은 색은 뺀다.
    auto& colors = m_state.customColors;
    auto end = std::remove(colors.begin(), colors.end(), color);
    std::fill(end, colors.end(), CLR_INVALID);
    std::rotate(colors.begin(), colors.end() - 1, colors.end());
    colors[0] = color;
}

void CMyPaintDlg::OnEditColors()
{
    // 대화 상자의 사용자 지정 색 16칸에 지금까지 고른 색을 채워 둔다.
    COLORREF custom[16];
    for (int i = 0; i < 16; ++i)
    {
        const COLORREF c = i < kCustomColorCount ? m_state.customColors[i] : CLR_INVALID;
        custom[i] = (c == CLR_INVALID) ? RGB(255, 255, 255) : c;
    }

    CColorDialog dlg(m_state.ActiveColor(), CC_FULLOPEN | CC_RGBINIT, this);
    dlg.m_cc.lpCustColors = custom;
    if (dlg.DoModal() != IDOK)
        return;

    const COLORREF color = dlg.GetColor();
    m_state.ActiveColor() = color;
    AddCustomColor(color);
    m_canvas.OnStateChanged();
    m_canvas.ApplyStateToSelectedObject(ActiveColorProperty());
    Refresh(kRefreshRibbon);
}

void CMyPaintDlg::OnTextFont()
{
    // 글꼴 크기는 96 DPI 기준 이미지 픽셀로 저장한다. 대화 상자는 화면 DPI를 쓰므로 변환한다.
    CClientDC screen(this);
    const int screenDpi = screen.GetDeviceCaps(LOGPIXELSY);

    LOGFONT lf = m_state.font;
    lf.lfHeight = MulDiv(lf.lfHeight, screenDpi, 96);
    CFontDialog dlg(&lf, CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS, nullptr, this);
    if (dlg.DoModal() != IDOK)
        return;

    dlg.GetCurrentFont(&lf);
    lf.lfHeight = -MulDiv(dlg.GetSize(), 96, 720);   // GetSize()는 1/10 포인트
    if (lf.lfHeight == 0)
        lf.lfHeight = -1;
    lf.lfQuality = ANTIALIASED_QUALITY;
    m_state.font = lf;
    m_canvas.OnStateChanged();
    m_canvas.ApplyStateToSelectedObject(StyleProperty::Font);
    Refresh(kRefreshRibbon);
}

// ---------------------------------------------------------------------------
// 보기

void CMyPaintDlg::OnZoomIn()
{
    m_canvas.ZoomIn();
}

void CMyPaintDlg::OnZoomOut()
{
    m_canvas.ZoomOut();
}

void CMyPaintDlg::OnZoom100()
{
    m_canvas.ZoomTo(1.0);
}

void CMyPaintDlg::OnZoomFit()
{
    m_canvas.ZoomToFit();
}

void CMyPaintDlg::OnViewGrid()
{
    m_state.showGrid = !m_state.showGrid;
    if (m_state.showGrid && m_state.zoom < 4.0)
        m_canvas.ZoomTo(8.0);   // 눈금선은 400% 이상에서 보인다.
    m_canvas.OnStateChanged();
}

void CMyPaintDlg::OnHelpAbout()
{
    AfxMessageBox(_T("MyPaint 1.0\n\n")
        _T("C++ 표준 라이브러리, MFC, Windows SDK만으로 만든 대화 상자 기반 그림판입니다.\n\n")
        _T("팁\n")
        _T("• 왼쪽 버튼은 색 1, 오른쪽 버튼은 색 2로 그립니다.\n")
        _T("• Shift를 누른 채 도형을 그리면 정비율로 그려집니다.\n")
        _T("• Ctrl+휠로 확대/축소, Shift+휠로 가로 스크롤합니다.\n")
        _T("• 도화지 오른쪽/아래 핸들을 끌어 도화지 크기를 바꿉니다.\n")
        _T("• 선택 영역은 방향키로 1픽셀씩 옮길 수 있습니다."),
        MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// 프로그램 아이콘 (리소스 파일 없이 GDI로 그린다)

HICON CMyPaintDlg::CreateAppIcon(int size)
{
    // 색 비트맵과 투명 마스크를 같은 모양으로 그린다.
    auto draw = [size](CDC& dc, bool mask)
    {
        const COLORREF bodyColor = mask ? RGB(0, 0, 0) : RGB(0, 103, 192);
        const int radius = (std::max)(2, size / 4);
        CBrush body(bodyColor);
        CPen pen(PS_SOLID, 1, bodyColor);
        CBrush* oldBrush = dc.SelectObject(&body);
        CPen* oldPen = dc.SelectObject(&pen);
        dc.RoundRect(0, 0, size, size, radius, radius);

        if (!mask)
        {
            // 팔레트 위의 물감 네 방울
            const COLORREF dots[] = { RGB(237, 28, 36), RGB(255, 201, 14), RGB(34, 177, 76), RGB(255, 255, 255) };
            const double cx[] = { 0.30, 0.68, 0.30, 0.68 };
            const double cy[] = { 0.30, 0.30, 0.68, 0.68 };
            const int r = (std::max)(2, size / 7);
            for (int i = 0; i < 4; ++i)
            {
                CBrush dot(dots[i]);
                CPen dotPen(PS_SOLID, 1, dots[i]);
                dc.SelectObject(&dot);
                dc.SelectObject(&dotPen);
                const int x = static_cast<int>(size * cx[i]);
                const int y = static_cast<int>(size * cy[i]);
                dc.Ellipse(x - r, y - r, x + r, y + r);
                dc.SelectObject(&body);
                dc.SelectObject(&pen);
            }
        }
        dc.SelectObject(oldPen);
        dc.SelectObject(oldBrush);
    };

    CClientDC screen(this);
    CDC dc;
    dc.CreateCompatibleDC(&screen);

    CBitmap color;
    color.CreateCompatibleBitmap(&screen, size, size);
    CBitmap* old = dc.SelectObject(&color);
    dc.FillSolidRect(0, 0, size, size, RGB(0, 0, 0));
    draw(dc, false);

    CBitmap mask;
    mask.CreateBitmap(size, size, 1, 1, nullptr);
    dc.SelectObject(&mask);
    dc.FillSolidRect(0, 0, size, size, RGB(255, 255, 255));   // 1 = 투명
    draw(dc, true);
    dc.SelectObject(old);

    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    return CreateIconIndirect(&info);
}
