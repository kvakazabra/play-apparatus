#ifndef PLAY_APPARATUS_SRC_FLASH_REQUEST_CONTEXT_HANDLER_H_
#define PLAY_APPARATUS_SRC_FLASH_REQUEST_CONTEXT_HANDLER_H_

#include "include/cef_base.h"
#include "include/cef_request_context_handler.h"

namespace play_apparatus {

class FlashRequestContextHandler final : public CefRequestContextHandler {
 public:
  void OnRequestContextInitialized(
      CefRefPtr<CefRequestContext> context) override;

 private:
  IMPLEMENT_REFCOUNTING(FlashRequestContextHandler);
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_FLASH_REQUEST_CONTEXT_HANDLER_H_
