#include "flash_request_context_handler.h"

#include "include/base/cef_logging.h"
#include "include/cef_request_context.h"
#include "include/cef_values.h"

namespace play_apparatus {

void FlashRequestContextHandler::OnRequestContextInitialized(
    CefRefPtr<CefRequestContext> context) {
  constexpr int kAllow = 1;
  CefRefPtr<CefValue> setting = CefValue::Create();
  setting->SetInt(kAllow);

  CefString error;
  if (!context->SetPreference("profile.default_content_setting_values.plugins",
                              setting, error)) {
    LOG(WARNING) << "Could not allow Pepper Flash: " << error.ToString();
  }
}

}  // namespace play_apparatus
