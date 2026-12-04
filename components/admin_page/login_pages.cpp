#include "login_pages.h"

#include "styles.h"

namespace admin {

void setup_page(PageWriter &out, const DeviceInfo &info, const Notice &notice) {
  begin_page(out, info, "Set a password", styles::LOGIN);
  login_header(out, info);
  out.raw("<form method=post action=/setup class=card><p>Choose a password for this page.</p>");
  notices(out, notice);
  password_input(out, "password", "Password", "required minlength=8 autocomplete=new-password autofocus");
  password_input(out, "repeat", "The same again", "required minlength=8 autocomplete=new-password");
  out.raw("<small>At least 8 characters.</small><button>Set password</button></form>");
  end_page(out, info);
}

void login_page(PageWriter &out, const DeviceInfo &info, const Notice &notice) {
  begin_page(out, info, "Log in", styles::LOGIN);
  login_header(out, info);
  out.raw("<form method=post action=/login class=card>");
  notices(out, notice);
  password_input(out, "password", "Password", "required autocomplete=current-password autofocus");
  out.raw("<button>Log in</button></form>");
  end_page(out, info);
}

}  // namespace admin
