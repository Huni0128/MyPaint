#pragma once

// 이미지 크기 조정 대화 상자 (백분율/픽셀, 가로 세로 비율 유지)
class CResizeDlg : public CDialog
{
public:
    CResizeDlg(int width, int height, CWnd* parent = nullptr);

    int NewWidth() const { return m_newWidth; }
    int NewHeight() const { return m_newHeight; }

protected:
    BOOL OnInitDialog() override;
    void OnOK() override;

    afx_msg void OnModeChanged();
    afx_msg void OnWidthChanged();
    afx_msg void OnHeightChanged();
    DECLARE_MESSAGE_MAP()

private:
    bool IsPercent() const;
    void ResetValues();
    void SyncOther(bool fromWidth);

    int m_width;
    int m_height;
    int m_newWidth;
    int m_newHeight;
    bool m_updating = false;
};
