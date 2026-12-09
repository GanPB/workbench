#pragma once

#include <iosfwd>
#include <string>

namespace wb {

class Document;

/// What geometry can leave Workbench as. Both formats carry triangles only: a
/// drawn line has no surface for STL to hold, and the project stays the place
/// where lines, guides and labels live.
enum class ExportFormat { Stl, Obj };

/// Writes every face of the document as triangles, in metres and Z-up, exactly
/// as the model is stored. STL is the binary flavour and OBJ is text with one
/// normal per triangle. Returns false, filling `error`, when the model has no
/// faces or the stream cannot be written.
bool exportDocument(const Document& document, ExportFormat format, std::ostream& out,
                    std::string* error = nullptr);

/// File-path convenience wrapper. `path` is UTF-8, like the save format's paths,
/// so a model exports under an accented name on Windows too.
bool exportDocumentFile(const Document& document, ExportFormat format, const std::string& path,
                        std::string* error = nullptr);

}  // namespace wb
