#ifndef LOKA_APP_DOC_PICTURECATALOG_HPP
#define LOKA_APP_DOC_PICTURECATALOG_HPP

#include <cstddef>

namespace loka
{
  namespace app
  {
    namespace doc
    {
      /** One baked picture identified by its exact UTF-8 name bytes. */
      struct PictureRow
      {
        const char *name;
        std::size_t nameLength;
        unsigned long id;
        unsigned char bag;
      };

      /** Static, bytewise name-ordered picture rows and their complete manifest's
          id-space stamp. An empty catalog has a null rows pointer. */
      struct PictureCatalog
      {
        unsigned long stamp;
        const PictureRow *rows;
        std::size_t count;
      };
    } // namespace doc
  } // namespace app
} // namespace loka

#endif // LOKA_APP_DOC_PICTURECATALOG_HPP
