#include "pch.h"
#include "PaintDocument.h"

namespace
{
constexpr size_t kMaxUndoCount = 50;
constexpr size_t kMaxUndoBytes = static_cast<size_t>(512) * 1024 * 1024;
}

PaintDocument::PaintDocument()
{
    NewImage(960, 600);
}

bool PaintDocument::NewImage(int width, int height)
{
    ImageOps::ImagePtr image = ImageOps::CreateCanvas(width, height, ImageOps::kWhite);
    if (!image)
        return false;

    m_image = std::move(image);
    m_path.Empty();
    ResetHistory();
    return true;
}

bool PaintDocument::Open(const CString& path, CString& error)
{
    ImageOps::ImagePtr image = ImageOps::LoadFromFile(path, error);
    if (!image)
        return false;

    m_image = std::move(image);
    m_path = path;
    ResetHistory();
    return true;
}

bool PaintDocument::Save(const CString& path)
{
    if (!ImageOps::SaveToFile(*m_image, path))
        return false;

    m_path = path;
    m_savedId = m_stateId;
    return true;
}

bool PaintDocument::ReplaceImage(ImageOps::ImagePtr image)
{
    if (!image)
        return false;
    m_image = std::move(image);
    return true;
}

void PaintDocument::PushUndo()
{
    m_undo.push_back({ ImageOps::Capture(*m_image), m_stateId });
    m_redo.clear();
    m_stateId = m_nextId++;
    TrimHistory();
}

void PaintDocument::DiscardLastUndo()
{
    if (m_undo.empty())
        return;

    Entry entry = std::move(m_undo.back());
    m_undo.pop_back();
    ImageOps::Restore(entry.snapshot, m_image);
    m_stateId = entry.stateId;
}

void PaintDocument::RestoreFromLastUndo()
{
    if (!m_undo.empty())
        ImageOps::Restore(m_undo.back().snapshot, m_image);
}

bool PaintDocument::Undo()
{
    if (m_undo.empty())
        return false;

    m_redo.push_back({ ImageOps::Capture(*m_image), m_stateId });
    Entry entry = std::move(m_undo.back());
    m_undo.pop_back();
    ImageOps::Restore(entry.snapshot, m_image);
    m_stateId = entry.stateId;
    return true;
}

bool PaintDocument::Redo()
{
    if (m_redo.empty())
        return false;

    m_undo.push_back({ ImageOps::Capture(*m_image), m_stateId });
    Entry entry = std::move(m_redo.back());
    m_redo.pop_back();
    ImageOps::Restore(entry.snapshot, m_image);
    m_stateId = entry.stateId;
    return true;
}

CString PaintDocument::DisplayName() const
{
    if (m_path.IsEmpty())
        return _T("제목 없음");
    return PathFindFileName(m_path);
}

void PaintDocument::ResetHistory()
{
    m_undo.clear();
    m_redo.clear();
    m_stateId = m_savedId = m_nextId++;
}

void PaintDocument::TrimHistory()
{
    size_t total = 0;
    for (const Entry& entry : m_undo)
        total += entry.snapshot.Bytes();

    // 개수 제한과 메모리 제한을 넘으면 가장 오래된 기록부터 버린다.
    while (m_undo.size() > kMaxUndoCount || (total > kMaxUndoBytes && m_undo.size() > 1))
    {
        total -= m_undo.front().snapshot.Bytes();
        m_undo.pop_front();
    }
}
