#include "WebScrollContext.hpp"
#include <algorithm>
#include <climits>
using namespace loka::app;
int WebScrollMetrics::boundedX(int x) const
{
  return std::max(0, std::min(x, this->documentWidth_ - this->viewportWidth_));
}
extern "C" int web_reported_scroll_y(int roundedY)
{
  return std::max(0, std::min(roundedY, static_cast<int>(SHRT_MAX)));
}
loka::core::Frame WebScrollMetrics::reportedOrigin(int x, int y) const
{
  return loka::core::Frame(this->boundedX(x), web_reported_scroll_y(y), 0, 0);
}
int WebScrollMetrics::commit(
    loka::web::Token token, const ScrollDestination &target, CommitKind kind, int &appliedX, int &appliedY) const
{
  int originY = 0;
  if (!target.isEnd())
  {
    originY = target.extentOrigin().y;
    if (kind == ApplyRequest)
      originY = std::max(0, std::min(originY, this->extent_ - this->viewportHeight_));
  }
  const int status = web_commit_scroll(token,
                                       this->rect_.x,
                                       this->rect_.y,
                                       this->rect_.width,
                                       this->rect_.height,
                                       this->axes_.canMove(ScrollViewVisit::X),
                                       this->documentWidth_,
                                       this->extent_,
                                       this->boundedX(target.x()),
                                       originY,
                                       target.isEnd(),
                                       kind == ReplayLayout,
                                       &appliedX,
                                       &appliedY);
  assert(status != loka::web::PROTOCOL && "Web scroll protocol refusal");
  if (status == loka::web::APPLIED)
  {
    const loka::core::Frame applied = this->reportedOrigin(appliedX, appliedY);
    appliedX = applied.x;
    appliedY = applied.y;
  }
  return status;
}
WebScrollContext::~WebScrollContext()
{
  delete this->metrics_;
}
bool WebScrollContext::commit(WebScrollMetrics *candidate)
{
  if (!candidate)
    return false;
  ScrollViewNode *node = this->owner()->asScrollViewNode();
  const loka::core::Frame target = node->requestedOrigin();
  int x = 0, y = 0;
  if (candidate->commit(this->token(), ScrollDestination::origin(target), WebScrollMetrics::ReplayLayout, x, y)
      != loka::web::APPLIED)
  {
    delete candidate;
    return false;
  }
  delete this->metrics_;
  this->metrics_ = candidate;
  node->publishViewport(x, y, candidate->width(), candidate->height());
  return true;
}
bool WebScrollContext::apply(const ScrollDestination &target)
{
  if (!this->metrics_)
    return false;
  int x = 0, y = 0;
  if (this->metrics_->commit(this->token(), target, WebScrollMetrics::ApplyRequest, x, y) != loka::web::APPLIED)
    return false;
  this->owner()->asScrollViewNode()->publishOrigin(x, y);
  return true;
}
bool WebScrollContext::active() const
{
  return this->attached() && this->metrics_ && this->controller_.acceptsInput();
}
void WebScrollContext::acceptScroll(int x, int y)
{
  if (!this->active())
    return;
  const loka::core::Frame applied = this->metrics_->reportedOrigin(x, y);
  this->owner()->asScrollViewNode()->publishOrigin(applied.x, applied.y);
}
