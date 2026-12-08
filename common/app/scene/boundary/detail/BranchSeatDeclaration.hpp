#ifndef LOKA_BRANCH_SEAT_DECLARATION_HPP
#define LOKA_BRANCH_SEAT_DECLARATION_HPP

#include "app/scene/composition/NodeComposition.hpp"
#include "app/scene/boundary/detail/BoundaryBranchSeatState.hpp"

namespace loka
{
  namespace app
  {
    namespace scene
    {

      /** Owns the definitions and nested seat plans of one completed declaration.
          A replacement is built separately and published only after materialization.
          The enclosing seat owns this scope; it does not own application State. */
      class BranchSeatDeclaration
      {
      public:
        virtual ~BranchSeatDeclaration() {}
        virtual bool matchesCurrentKey() const = 0;

        /** Materialize this completed declaration within its captured plan scope.
            Specialized declarations may supply an already constructed arm owner. */
        virtual NodeMaterializationResult materialize(ComponentContext &, Node *parent)
        {
          return this->composition.createNodeFromDefinitionResult(
              this->composition.root(), parent, &this->seats);
        }

        /** Complete the window with a distinct runtime branch root. */
        bool completeWindow()
        {
          if (!this->composition.encloseRoot())
            return false;
          this->composition.assignCompositionSeatSlots();
          return true;
        }

        NodeComposition composition;
        BoundaryBranchSeatState seats;

      protected:
        BranchSeatDeclaration() {}

      private:
        BranchSeatDeclaration(const BranchSeatDeclaration &);
        BranchSeatDeclaration &operator=(const BranchSeatDeclaration &);
      };

      /** Owns a materializing declaration until it is staged or published.
          Discarding it withdraws the requests installed by its own plans.
          Deeper unpublished declarations have the same owner in the staging chain. */
      class PendingBranchDeclaration : public loka::core::OwnedDef<BranchSeatDeclaration>
      {
      public:
        explicit PendingBranchDeclaration(BranchSeatDeclaration *candidate = 0)
            : loka::core::OwnedDef<BranchSeatDeclaration>(candidate)
        {
        }
        ~PendingBranchDeclaration()
        {
          if (this->isSet())
            this->get()->seats.cancelReservationRequests();
        }
      };

    } // namespace scene
  } // namespace app
} // namespace loka
#endif
