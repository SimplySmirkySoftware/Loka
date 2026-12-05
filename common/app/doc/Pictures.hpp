#ifndef LOKA_APP_DOC_PICTURES_HPP
#define LOKA_APP_DOC_PICTURES_HPP

namespace loka
{
  namespace app
  {
    namespace doc
    {
      class PicturePack;

      /** Registers the config's picture pack. The config outlives App and its windows. */
      class Pictures
      {
      public:
        explicit Pictures(PicturePack &pack)
            : pack_(pack)
        {
        }
        PicturePack &pack() const
        {
          return this->pack_;
        }

      private:
        PicturePack &pack_;
      };
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
