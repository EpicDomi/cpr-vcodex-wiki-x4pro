#pragma once

// What a reader exposes to a Bluetooth remote (ActivityManager::remoteTurn /
// remoteShortcut). Upstream CrossPoint routes these through its abstract
// ReaderActivity base; this fork keeps standalone readers, so each one
// implements this small interface instead (Activity::remoteReaderTarget()).
class RemoteReaderTarget {
 public:
  // True once the current page is on screen; a remote turn before that is refused.
  virtual bool remotePageRendered() const = 0;
  // True while a toolbar, panel or menu over the page owns the device keys.
  virtual bool inputOverPage() const { return false; }
  virtual bool pageTurn(bool isForward) = 0;
  virtual bool skipPages(int amount) { return pageTurn(amount > 0); }
  // A remote asks for the reader menu (true) or a new clipping (false).
  virtual bool remoteShortcut(bool /*readerMenu*/) { return false; }

 protected:
  ~RemoteReaderTarget() = default;
};
