#pragma once
#include "PaintTypes.h"
#include "PaintDocument.h"
#include "ToolRibbon.h"
#include "CanvasView.h"
#include "StatusPanel.h"

// 메인 대화 상자. 리본, 도화지, 상태 표시줄을 배치하고 메뉴/단축키 명령을 처리한다.
class CMyPaintDlg : public CDialog
{
public:
    explicit CMyPaintDlg(CWnd* pParent = nullptr);
    ~CMyPaintDlg() override;

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_MYPAINT_DIALOG };
#endif

protected:
    BOOL OnInitDialog() override;
    BOOL PreTranslateMessage(MSG* pMsg) override;
    void OnOK() override;
    void OnCancel() override;

    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
    afx_msg void OnDestroy();
    afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu);
    afx_msg void OnDropFiles(HDROP hDropInfo);
    afx_msg void OnClipboardUpdate();
    afx_msg LRESULT OnDpiChanged(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnAppRefresh(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnPalettePick(WPARAM wParam, LPARAM lParam);

    // 파일
    afx_msg void OnFileNew();
    afx_msg void OnFileOpen();
    afx_msg void OnFileSave();
    afx_msg void OnFileSaveAs();
    afx_msg void OnFileExit();
    // 편집
    afx_msg void OnEditUndo();
    afx_msg void OnEditRedo();
    afx_msg void OnEditCut();
    afx_msg void OnEditCopy();
    afx_msg void OnEditPaste();
    afx_msg void OnEditDelete();
    afx_msg void OnEditSelectAll();
    // 이미지
    afx_msg void OnImageCrop();
    afx_msg void OnImageResize();
    afx_msg void OnImageTransform(UINT nID);
    afx_msg void OnObjectCommand(UINT nID);
    // 도구, 색
    afx_msg void OnToolCommand(UINT nID);
    afx_msg void OnBrushCommand(UINT nID);
    afx_msg void OnShapeCommand(UINT nID);
    afx_msg void OnSizeCommand(UINT nID);
    afx_msg void OnOutlineFillCommand(UINT nID);
    afx_msg void OnColorSlot(UINT nID);
    afx_msg void OnSwapColors();
    afx_msg void OnEditColors();
    afx_msg void OnTextFont();
    // 보기
    afx_msg void OnZoomIn();
    afx_msg void OnZoomOut();
    afx_msg void OnZoom100();
    afx_msg void OnZoomFit();
    afx_msg void OnViewGrid();
    afx_msg void OnHelpAbout();
    DECLARE_MESSAGE_MAP()

private:
    int S(int value) const { return MulDiv(value, m_dpi, 96); }
    void ApplyDpi();
    void LayoutChildren();
    void Refresh(WPARAM flags);
    void UpdateTitle();
    void UpdateStatus();

    bool IsCommandEnabled(UINT id) const;
    bool IsCommandChecked(UINT id) const;

    void SetTool(Tool tool);
    bool ConfirmDiscard();
    bool SaveTo(const CString& path);
    bool OpenFile(const CString& path);
    void AddCustomColor(COLORREF color);
    // 이미지 전체 변환: 기록을 남기고 객체를 모두 비트맵에 굳힌 뒤 transform 결과로 바꾼다.
    // transform이 실패하면 기록과 굳히기를 되돌리고 false
    bool TransformWholeImage(const std::function<ImageOps::ImagePtr(CImage&)>& transform);
    // 이미지 전체 90도 회전/대칭: 비트맵은 transform 결과로 바꾸고, 객체는 굳히지 않고 같은 자리를 따라가게 옮긴다.
    bool FlipRotateWholeImage(FlipRotate op, const std::function<ImageOps::ImagePtr(CImage&)>& transform);
    // 팔레트 왼쪽 클릭, 색 편집이 바꾸는 색(색 1 또는 색 2)
    StyleProperty ActiveColorProperty() const;
    HICON CreateAppIcon(int size);

    PaintDocument m_doc;
    PaintState m_state;
    CToolRibbon m_ribbon;
    CCanvasView m_canvas;
    CStatusPanel m_status;

    HACCEL m_accel = nullptr;
    HICON m_iconBig = nullptr;
    HICON m_iconSmall = nullptr;
    int m_dpi = 96;
};
