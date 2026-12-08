#include "pch.h"
#include "ResizeDlg.h"
#include "ImageOps.h"
#include "Resource.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CResizeDlg, CDialog)
    ON_BN_CLICKED(IDC_RADIO_PERCENT, &CResizeDlg::OnModeChanged)
    ON_BN_CLICKED(IDC_RADIO_PIXEL, &CResizeDlg::OnModeChanged)
    ON_EN_CHANGE(IDC_EDIT_W, &CResizeDlg::OnWidthChanged)
    ON_EN_CHANGE(IDC_EDIT_H, &CResizeDlg::OnHeightChanged)
END_MESSAGE_MAP()

CResizeDlg::CResizeDlg(int width, int height, CWnd* parent)
    : CDialog(IDD_RESIZE, parent), m_width(width), m_height(height), m_newWidth(width), m_newHeight(height)
{
}

BOOL CResizeDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    CString original;
    original.Format(_T("현재 크기: %d × %d 픽셀"), m_width, m_height);
    SetDlgItemText(IDC_STATIC_ORIG, original);

    CheckRadioButton(IDC_RADIO_PERCENT, IDC_RADIO_PIXEL, IDC_RADIO_PERCENT);
    CheckDlgButton(IDC_CHECK_ASPECT, BST_CHECKED);
    ResetValues();
    return TRUE;
}

bool CResizeDlg::IsPercent() const
{
    return IsDlgButtonChecked(IDC_RADIO_PERCENT) == BST_CHECKED;
}

void CResizeDlg::ResetValues()
{
    m_updating = true;
    SetDlgItemInt(IDC_EDIT_W, IsPercent() ? 100 : m_width, FALSE);
    SetDlgItemInt(IDC_EDIT_H, IsPercent() ? 100 : m_height, FALSE);
    m_updating = false;
}

void CResizeDlg::OnModeChanged()
{
    ResetValues();
}

void CResizeDlg::SyncOther(bool fromWidth)
{
    if (m_updating || IsDlgButtonChecked(IDC_CHECK_ASPECT) != BST_CHECKED)
        return;

    BOOL ok = FALSE;
    const int value = static_cast<int>(GetDlgItemInt(fromWidth ? IDC_EDIT_W : IDC_EDIT_H, &ok, FALSE));
    if (!ok)
        return;

    int other = value;
    if (!IsPercent())
    {
        other = fromWidth
            ? static_cast<int>(std::lround(static_cast<double>(value) * m_height / m_width))
            : static_cast<int>(std::lround(static_cast<double>(value) * m_width / m_height));
    }

    m_updating = true;
    SetDlgItemInt(fromWidth ? IDC_EDIT_H : IDC_EDIT_W, (std::max)(1, other), FALSE);
    m_updating = false;
}

void CResizeDlg::OnWidthChanged()
{
    SyncOther(true);
}

void CResizeDlg::OnHeightChanged()
{
    SyncOther(false);
}

void CResizeDlg::OnOK()
{
    BOOL okW = FALSE;
    BOOL okH = FALSE;
    const int w = static_cast<int>(GetDlgItemInt(IDC_EDIT_W, &okW, FALSE));
    const int h = static_cast<int>(GetDlgItemInt(IDC_EDIT_H, &okH, FALSE));
    if (!okW || !okH || w <= 0 || h <= 0)
    {
        AfxMessageBox(_T("1 이상의 숫자를 입력해 주세요."), MB_ICONWARNING);
        return;
    }

    if (IsPercent())
    {
        m_newWidth = static_cast<int>(std::lround(m_width * w / 100.0));
        m_newHeight = static_cast<int>(std::lround(m_height * h / 100.0));
    }
    else
    {
        m_newWidth = w;
        m_newHeight = h;
    }
    m_newWidth = (std::max)(1, m_newWidth);
    m_newHeight = (std::max)(1, m_newHeight);

    if (m_newWidth > ImageOps::kMaxImageSide || m_newHeight > ImageOps::kMaxImageSide)
    {
        CString message;
        message.Format(_T("가로, 세로는 %d픽셀 이하여야 합니다."), ImageOps::kMaxImageSide);
        AfxMessageBox(message, MB_ICONWARNING);
        return;
    }
    CDialog::OnOK();
}
