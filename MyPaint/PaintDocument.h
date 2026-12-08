#pragma once
#include "ImageOps.h"

// 도화지 이미지, 파일 경로, 실행 취소/다시 실행 기록을 관리한다.
class PaintDocument
{
public:
    PaintDocument();

    bool NewImage(int width, int height);
    bool Open(const CString& path, CString& error);
    bool Save(const CString& path);

    CImage& Image() { return *m_image; }
    int Width() const { return m_image->GetWidth(); }
    int Height() const { return m_image->GetHeight(); }

    // 이미지를 통째로 바꾼다. 호출 전에 PushUndo()를 해 두어야 한다.
    bool ReplaceImage(ImageOps::ImagePtr image);

    // 수정 직전에 호출해 현재 상태를 기록한다.
    void PushUndo();
    // 마지막 기록으로 되돌리고 그 기록을 버린다(아무것도 바뀌지 않은 작업 취소용).
    void DiscardLastUndo();
    // 마지막 기록의 픽셀을 다시 복사한다(도형 드래그 미리보기용).
    void RestoreFromLastUndo();

    bool Undo();
    bool Redo();
    bool CanUndo() const { return !m_undo.empty(); }
    bool CanRedo() const { return !m_redo.empty(); }

    bool IsModified() const { return m_stateId != m_savedId; }
    const CString& Path() const { return m_path; }
    CString DisplayName() const;

private:
    struct Entry
    {
        ImageOps::Snapshot snapshot;
        unsigned stateId = 0;
    };

    void ResetHistory();
    void TrimHistory();

    ImageOps::ImagePtr m_image;
    std::deque<Entry> m_undo;
    std::vector<Entry> m_redo;
    // 상태마다 고유 번호를 붙여 저장 시점과 비교해 수정 여부를 판단한다.
    unsigned m_stateId = 0;
    unsigned m_savedId = 0;
    unsigned m_nextId = 1;
    CString m_path;
};
