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
    m_objects.clear();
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
    m_objects.clear();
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

ObjectId PaintDocument::AddObject(ObjectData data)
{
    const ObjectId id = m_nextObjectId++;
    m_objects.push_back(PaintObject{ id, std::move(data) });
    return id;
}

PaintObject* PaintDocument::FindObject(ObjectId id)
{
    for (PaintObject& object : m_objects)
    {
        if (object.id == id)
            return &object;
    }
    return nullptr;
}

const PaintObject* PaintDocument::FindObject(ObjectId id) const
{
    return const_cast<PaintDocument*>(this)->FindObject(id);
}

PaintDocument::Entry PaintDocument::CaptureState(const Entry* neighbor) const
{
    Entry entry;
    if (neighbor && neighbor->pixels && ImageOps::Matches(*neighbor->pixels, *m_image))
        entry.pixels = neighbor->pixels;
    else
        entry.pixels = std::make_shared<const ImageOps::Snapshot>(ImageOps::Capture(*m_image));
    entry.objects = m_objects;
    entry.stateId = m_stateId;
    return entry;
}

void PaintDocument::RestoreState(Entry&& entry)
{
    ImageOps::Restore(*entry.pixels, m_image);
    m_objects = std::move(entry.objects);
    m_stateId = entry.stateId;
}

void PaintDocument::PushUndo()
{
    m_undo.push_back(CaptureState(m_undo.empty() ? nullptr : &m_undo.back()));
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
    RestoreState(std::move(entry));
}

void PaintDocument::RestoreFromLastUndo()
{
    if (!m_undo.empty())
        ImageOps::Restore(*m_undo.back().pixels, m_image);
}

bool PaintDocument::Undo()
{
    if (m_undo.empty())
        return false;

    // 되돌릴 기록과 현재 픽셀이 같으면(객체만 바뀐 작업) 사본을 함께 쓴다.
    m_redo.push_back(CaptureState(&m_undo.back()));
    Entry entry = std::move(m_undo.back());
    m_undo.pop_back();
    RestoreState(std::move(entry));
    return true;
}

bool PaintDocument::Redo()
{
    if (m_redo.empty())
        return false;

    m_undo.push_back(CaptureState(&m_redo.back()));
    Entry entry = std::move(m_redo.back());
    m_redo.pop_back();
    RestoreState(std::move(entry));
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
    // 픽셀 사본은 이웃 기록끼리만 함께 쓰므로, 앞 기록과 다른 사본만 센다.
    auto totalBytes = [this]()
    {
        size_t total = 0;
        const ImageOps::Snapshot* previous = nullptr;
        for (const Entry& entry : m_undo)
        {
            if (entry.pixels.get() != previous)
                total += entry.pixels->Bytes();
            previous = entry.pixels.get();
        }
        return total;
    };

    // 개수 제한과 메모리 제한을 넘으면 가장 오래된 기록부터 버린다.
    while (m_undo.size() > kMaxUndoCount || (m_undo.size() > 1 && totalBytes() > kMaxUndoBytes))
        m_undo.pop_front();
}
