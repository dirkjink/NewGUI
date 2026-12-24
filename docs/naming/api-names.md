# Public names after the switch

Generated before the switch from the installed headers of the preset `skia`; a record, no longer updated. The script is gone (ADR-134 names its last commit). The rules are in [ADR-134](../adr/134-names-of-the-template.md); the complete table, all 5110 public names, is [api-names.json](api-names.json).

## Names to approve

Names the rules cannot give: keyword clashes, Haiku names that read badly without Haiku, two old names that meet in one.

| Old | New | Why |
|---|---|---|
| `ngui::AccessibleRole::Switch` | `ngui::accessibility::AccessibleRole::toggle_switch` | keyword switch |
| `ngui::AccessibleState::Default` | `ngui::accessibility::AccessibleState::is_default` | keyword default; the default button |
| `ngui::BAlignment::Horizontal` | *(removed)* | the public member horizontal says the same |
| `ngui::BAlignment::Vertical` | *(removed)* | the public member vertical says the same |
| `ngui::BBox` | `ngui::widgets::GroupBox` | renamed |
| `ngui::BColorWhich` | `ngui::look::ColorRole` | renamed |
| `ngui::BCursorID` | `ngui::StandardCursor` | renamed |
| `ngui::BDateFormatStyle::Long` | `ngui::locale::DateFormatStyle::long_form` | keyword long |
| `ngui::BDateFormatStyle::Short` | `ngui::locale::DateFormatStyle::short_form` | keyword short |
| `ngui::BFilePanelButton::Default` | `ngui::widgets::FilePanelButton::default_button` | keyword default |
| `ngui::BFontSpacing::Char` | `ngui::text::FontSpacing::character` | keyword char |
| `ngui::BLocaleRoster::Default` | `ngui::locale::LocaleRoster::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::BLocker::Lock` | *(removed)* | merged into lock(), which returns the bool |
| `ngui::BLocker::Unlock` | *(removed)* | merged into unlock() |
| `ngui::BPrintService::Default` | `ngui::print::PrintService::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::BSeparatorView` | `ngui::widgets::Separator` | renamed |
| `ngui::BStringView` | `ngui::widgets::Label` | renamed |
| `ngui::BTextControl` | `ngui::widgets::TextField` | renamed |
| `ngui::BTextView::Delete` | `ngui::widgets::TextView::erase` | keyword delete; as std::string::erase |
| `ngui::BTextView::SetTextColor` | `ngui::widgets::TextView::set_text_color` | merged: ngui::BTextView::SetTextUIColor |
| `ngui::BTextView::SetTextUIColor` | `ngui::widgets::TextView::set_text_color` | an overload for a ColorRole, as set_view_color |
| `ngui::BTimeFormatStyle::Short` | `ngui::locale::TimeFormatStyle::short_form` | keyword short |
| `ngui::BTypeCode::Bool` | `ngui::TypeCode::boolean` | keyword bool |
| `ngui::BTypeCode::Double` | `ngui::TypeCode::float64` | keyword double; as int64 |
| `ngui::BTypeCode::Float` | `ngui::TypeCode::float32` | keyword float; as int32 |
| `ngui::BView::SetViewColor` | `ngui::View::set_view_color` | merged: ngui::BView::SetViewUIColor |
| `ngui::BView::SetViewUIColor` | `ngui::View::set_view_color` | an overload of set_view_color(Color) for a ColorRole (ADR-130) |
| `ngui::BView::ViewUIColor` | `ngui::View::view_color_role` | the role the view color follows |
| `ngui::Clock::Default` | `ngui::Clock::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::ColorWellStyle::Default` | `ngui::look::ColorWellStyle::standard` | keyword default |
| `ngui::LookRegistry::Default` | `ngui::look::LookRegistry::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::LookRegistry::Register` | `ngui::look::LookRegistry::add` | keyword register |
| `ngui::Palette::Default` | `ngui::look::Palette::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::TextSystem::Default` | `ngui::text::TextSystem::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::VectorIconRenderer::Default` | `ngui::gfx::VectorIconRenderer::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::gfx::BackendRegistry::Default` | `ngui::gfx::BackendRegistry::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::gfx::BackendRegistry::Register` | `ngui::gfx::BackendRegistry::add` | keyword register |
| `ngui::gfx::Blend2DBackend::Register` | `ngui::gfx::Blend2DBackend::add_to_registry` | keyword register |
| `ngui::gfx::ExportBackend::Export` | `ngui::gfx::ExportBackend::write` | keyword export; it writes the list to a stream |
| `ngui::gfx::ImageRegistry::Default` | `ngui::gfx::ImageRegistry::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::gfx::ImageRegistry::Register` | `ngui::gfx::ImageRegistry::add` | keyword register |
| `ngui::gfx::LinearGradient::Stops` | `ngui::gfx::LinearGradient::used_stops` | the member stops holds all four |
| `ngui::gfx::PdfExportBackend::Export` | `ngui::gfx::PdfExportBackend::write` | keyword export; it writes the list to a stream |
| `ngui::gfx::SkiaBackend::Register` | `ngui::gfx::SkiaBackend::add_to_registry` | keyword register |
| `ngui::gfx::SvgExportBackend::Export` | `ngui::gfx::SvgExportBackend::write` | keyword export; it writes the list to a stream |
| `ngui::gfx::clipping_rect` | `ngui::gfx::ClippingRect` | Haiku's spelling of a type |
| `ngui::kAboutRequested` | `ngui::msg_about_requested` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kAppActivated` | `ngui::msg_app_activated` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kArgvReceived` | `ngui::msg_argv_received` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kBlendingChanged` | `ngui::msg_blending_changed` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kCancel` | `ngui::msg_cancel` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kColorsUpdated` | `ngui::msg_colors_updated` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kCopy` | `ngui::msg_copy` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kCountProperties` | `ngui::msg_count_properties` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kCreateProperty` | `ngui::msg_create_property` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kCut` | `ngui::msg_cut` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDeleteProperty` | `ngui::msg_delete_property` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDropBegin` | `ngui::msg_drop_begin` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDropComplete` | `ngui::msg_drop_complete` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDropFile` | `ngui::msg_drop_file` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDropPosition` | `ngui::msg_drop_position` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kDropText` | `ngui::msg_drop_text` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kExecuteProperty` | `ngui::msg_execute_property` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kGetProperty` | `ngui::msg_get_property` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kGetSupportedSuites` | `ngui::msg_get_supported_suites` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kInputMethodEvent` | `ngui::msg_input_method_event` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kKeyDown` | `ngui::msg_key_down` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kKeyUp` | `ngui::msg_key_up` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kLookChanged` | `ngui::msg_look_changed` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMessageNotUnderstood` | `ngui::msg_message_not_understood` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMimeData` | `ngui::msg_mime_data` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMinimize` | `ngui::msg_minimize` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMouseDown` | `ngui::msg_mouse_down` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMouseIdle` | `ngui::msg_mouse_idle` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMouseMoved` | `ngui::msg_mouse_moved` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMouseUp` | `ngui::msg_mouse_up` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kMouseWheelChanged` | `ngui::msg_mouse_wheel_changed` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kNoReply` | `ngui::msg_no_reply` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kPaste` | `ngui::msg_paste` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kPulse` | `ngui::msg_pulse` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kQuitRequested` | `ngui::msg_quit_requested` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kReadyToRun` | `ngui::msg_ready_to_run` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kRefsReceived` | `ngui::msg_refs_received` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kReply` | `ngui::msg_reply` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kResetStatusBar` | `ngui::msg_reset_status_bar` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kSaveRequested` | `ngui::msg_save_requested` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kScreenChanged` | `ngui::msg_screen_changed` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kSelectAll` | `ngui::msg_select_all` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kSetProperty` | `ngui::msg_set_property` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kSimpleData` | `ngui::msg_simple_data` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kUndo` | `ngui::msg_undo` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kUpdateStatusBar` | `ngui::msg_update_status_bar` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kWindowActivated` | `ngui::msg_window_activated` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kWindowMoved` | `ngui::msg_window_moved` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::kWindowResized` | `ngui::msg_window_resized` | a message code: msg_, so that no local or method of the name hides it (reply, copy; MSVC C4459) |
| `ngui::keys::kDelete` | `ngui::keys::del` | keyword delete; DEL is the ASCII name of 0x7f |
| `ngui::platform::CursorShape` | `ngui::platform::extension::CursorSpec` | CursorShape is an X11 macro (ADR-129); Spec as WindowSpec beside it |
| `ngui::platform::PlatformRegistry::Default` | `ngui::platform::PlatformRegistry::get_default` | keyword default; the pair of set_default(), as std::pmr::get_default_resource() |
| `ngui::platform::PlatformRegistry::Register` | `ngui::platform::PlatformRegistry::add` | keyword register |
| `ngui::platform::SdlPlatform::Register` | `ngui::platform::SdlPlatform::add_to_registry` | keyword register |

## Headers

| Old | New |
|---|---|
| `<libngui/AbstractLayout.hpp>` | `<libngui/layout/abstract_layout.hpp>` |
| `<libngui/AbstractLayoutItem.hpp>` | `<libngui/layout/abstract_layout_item.hpp>` |
| `<libngui/AbstractSpinner.hpp>` | `<libngui/widgets/abstract_spinner.hpp>` |
| `<libngui/Accessibility.hpp>` | `<libngui/accessibility/accessibility.hpp>` |
| `<libngui/Alert.hpp>` | `<libngui/widgets/alert.hpp>` |
| `<libngui/AppDefs.hpp>` | `<libngui/app_defs.hpp>` |
| `<libngui/Application.hpp>` | `<libngui/application.hpp>` |
| `<libngui/Autolock.hpp>` | `<libngui/autolock.hpp>` |
| `<libngui/BeLook.hpp>` | `<libngui/look/be_look.hpp>` |
| `<libngui/Bitmap.hpp>` | `<libngui/gfx/bitmap.hpp>` |
| `<libngui/Box.hpp>` | `<libngui/widgets/group_box.hpp>` |
| `<libngui/Button.hpp>` | `<libngui/widgets/button.hpp>` |
| `<libngui/CardLayout.hpp>` | `<libngui/layout/card_layout.hpp>` |
| `<libngui/CardView.hpp>` | `<libngui/layout/card_view.hpp>` |
| `<libngui/Catalog.hpp>` | `<libngui/locale/catalog.hpp>` |
| `<libngui/ChannelControl.hpp>` | `<libngui/widgets/channel_control.hpp>` |
| `<libngui/ChannelSlider.hpp>` | `<libngui/widgets/channel_slider.hpp>` |
| `<libngui/CheckBox.hpp>` | `<libngui/widgets/check_box.hpp>` |
| `<libngui/Clipboard.hpp>` | `<libngui/clipboard.hpp>` |
| `<libngui/Clock.hpp>` | `<libngui/clock.hpp>` |
| `<libngui/ColorControl.hpp>` | `<libngui/widgets/color_control.hpp>` |
| `<libngui/ColorWell.hpp>` | `<libngui/widgets/color_well.hpp>` |
| `<libngui/ColumnListView.hpp>` | `<libngui/widgets/column_list_view.hpp>` |
| `<libngui/ColumnTypes.hpp>` | `<libngui/widgets/column_types.hpp>` |
| `<libngui/Control.hpp>` | `<libngui/widgets/control.hpp>` |
| `<libngui/ControlLook.hpp>` | `<libngui/look/control_look.hpp>` |
| `<libngui/Cursor.hpp>` | `<libngui/cursor.hpp>` |
| `<libngui/DateFormat.hpp>` | `<libngui/locale/date_format.hpp>` |
| `<libngui/DecimalSpinner.hpp>` | `<libngui/widgets/decimal_spinner.hpp>` |
| `<libngui/Error.hpp>` | `<libngui/error.hpp>` |
| `<libngui/Export.hpp>` | `<libngui/export.hpp>` |
| `<libngui/ExportBlend2D.hpp>` | `<libngui/export_blend2d.hpp>` |
| `<libngui/ExportSkia.hpp>` | `<libngui/export_skia.hpp>` |
| `<libngui/ExportSvg.hpp>` | `<libngui/export_svg.hpp>` |
| `<libngui/ExportTestkit.hpp>` | `<libngui/export_testkit.hpp>` |
| `<libngui/ExportText.hpp>` | `<libngui/export_text.hpp>` |
| `<libngui/FilePanel.hpp>` | `<libngui/widgets/file_panel.hpp>` |
| `<libngui/Flags.hpp>` | `<libngui/flags.hpp>` |
| `<libngui/FlatLook.hpp>` | `<libngui/look/flat_look.hpp>` |
| `<libngui/Font.hpp>` | `<libngui/text/font.hpp>` |
| `<libngui/GridLayout.hpp>` | `<libngui/layout/grid_layout.hpp>` |
| `<libngui/GridView.hpp>` | `<libngui/layout/grid_view.hpp>` |
| `<libngui/GroupLayout.hpp>` | `<libngui/layout/group_layout.hpp>` |
| `<libngui/GroupView.hpp>` | `<libngui/layout/group_view.hpp>` |
| `<libngui/HaikuLook.hpp>` | `<libngui/look/haiku_look.hpp>` |
| `<libngui/Handler.hpp>` | `<libngui/handler.hpp>` |
| `<libngui/IconUtils.hpp>` | `<libngui/gfx/icon_utils.hpp>` |
| `<libngui/InterfaceDefs.hpp>` | `<libngui/interface_defs.hpp>` |
| `<libngui/Invoker.hpp>` | `<libngui/invoker.hpp>` |
| `<libngui/Layout.hpp>` | `<libngui/layout/layout.hpp>` |
| `<libngui/LayoutBuilder.hpp>` | `<libngui/layout/layout_builder.hpp>` |
| `<libngui/LayoutContext.hpp>` | `<libngui/layout/layout_context.hpp>` |
| `<libngui/LayoutItem.hpp>` | `<libngui/layout/layout_item.hpp>` |
| `<libngui/LayoutUtils.hpp>` | `<libngui/layout/layout_utils.hpp>` |
| `<libngui/ListItem.hpp>` | `<libngui/widgets/list_item.hpp>` |
| `<libngui/ListView.hpp>` | `<libngui/widgets/list_view.hpp>` |
| `<libngui/LocaleRoster.hpp>` | `<libngui/locale/locale_roster.hpp>` |
| `<libngui/Locker.hpp>` | `<libngui/locker.hpp>` |
| `<libngui/LookPlugin.hpp>` | `<libngui/look/extension/look_plugin.hpp>` |
| `<libngui/LookRegistry.hpp>` | `<libngui/look/look_registry.hpp>` |
| `<libngui/Looper.hpp>` | `<libngui/looper.hpp>` |
| `<libngui/Material.hpp>` | `<libngui/look/material.hpp>` |
| `<libngui/Menu.hpp>` | `<libngui/widgets/menu.hpp>` |
| `<libngui/MenuBar.hpp>` | `<libngui/widgets/menu_bar.hpp>` |
| `<libngui/MenuField.hpp>` | `<libngui/widgets/menu_field.hpp>` |
| `<libngui/MenuItem.hpp>` | `<libngui/widgets/menu_item.hpp>` |
| `<libngui/Message.hpp>` | `<libngui/message.hpp>` |
| `<libngui/MessageFilter.hpp>` | `<libngui/message_filter.hpp>` |
| `<libngui/MessageRunner.hpp>` | `<libngui/message_runner.hpp>` |
| `<libngui/Messenger.hpp>` | `<libngui/messenger.hpp>` |
| `<libngui/MimeType.hpp>` | `<libngui/mime_type.hpp>` |
| `<libngui/Notification.hpp>` | `<libngui/notification.hpp>` |
| `<libngui/NumberFormat.hpp>` | `<libngui/locale/number_format.hpp>` |
| `<libngui/OptionControl.hpp>` | `<libngui/widgets/option_control.hpp>` |
| `<libngui/OptionPopUp.hpp>` | `<libngui/widgets/option_pop_up.hpp>` |
| `<libngui/OutlineListView.hpp>` | `<libngui/widgets/outline_list_view.hpp>` |
| `<libngui/Palette.hpp>` | `<libngui/look/palette.hpp>` |
| `<libngui/Picture.hpp>` | `<libngui/gfx/picture.hpp>` |
| `<libngui/PictureButton.hpp>` | `<libngui/widgets/picture_button.hpp>` |
| `<libngui/Polygon.hpp>` | `<libngui/gfx/polygon.hpp>` |
| `<libngui/PopUpMenu.hpp>` | `<libngui/widgets/pop_up_menu.hpp>` |
| `<libngui/PrintJob.hpp>` | `<libngui/print/print_job.hpp>` |
| `<libngui/PropertyInfo.hpp>` | `<libngui/property_info.hpp>` |
| `<libngui/RadioButton.hpp>` | `<libngui/widgets/radio_button.hpp>` |
| `<libngui/Recording.hpp>` | `<libngui/remote/recording.hpp>` |
| `<libngui/RemoteControl.hpp>` | `<libngui/remote/remote_control.hpp>` |
| `<libngui/ScrollBar.hpp>` | `<libngui/widgets/scroll_bar.hpp>` |
| `<libngui/ScrollView.hpp>` | `<libngui/widgets/scroll_view.hpp>` |
| `<libngui/SeparatorItem.hpp>` | `<libngui/widgets/separator_item.hpp>` |
| `<libngui/SeparatorView.hpp>` | `<libngui/widgets/separator.hpp>` |
| `<libngui/Shape.hpp>` | `<libngui/gfx/shape.hpp>` |
| `<libngui/SkiaPrintService.hpp>` | `<libngui/print/skia_print_service.hpp>` |
| `<libngui/Slider.hpp>` | `<libngui/widgets/slider.hpp>` |
| `<libngui/SpaceLayoutItem.hpp>` | `<libngui/layout/space_layout_item.hpp>` |
| `<libngui/Spinner.hpp>` | `<libngui/widgets/spinner.hpp>` |
| `<libngui/SplitView.hpp>` | `<libngui/layout/split_view.hpp>` |
| `<libngui/StatusBar.hpp>` | `<libngui/widgets/status_bar.hpp>` |
| `<libngui/StringItem.hpp>` | `<libngui/widgets/string_item.hpp>` |
| `<libngui/StringView.hpp>` | `<libngui/widgets/label.hpp>` |
| `<libngui/SupportDefs.hpp>` | *(removed)*: `min_c` and `max_c` are `std::min` and `std::max` |
| `<libngui/Switch.hpp>` | `<libngui/widgets/switch.hpp>` |
| `<libngui/TabView.hpp>` | `<libngui/widgets/tab_view.hpp>` |
| `<libngui/TextControl.hpp>` | `<libngui/widgets/text_field.hpp>` |
| `<libngui/TextLayout.hpp>` | `<libngui/text/text_layout.hpp>` |
| `<libngui/TextSystem.hpp>` | `<libngui/text/text_system.hpp>` |
| `<libngui/TextView.hpp>` | `<libngui/widgets/text_view.hpp>` |
| `<libngui/ToolTip.hpp>` | `<libngui/widgets/tool_tip.hpp>` |
| `<libngui/TwoDimensionalLayout.hpp>` | `<libngui/layout/two_dimensional_layout.hpp>` |
| `<libngui/UnicodeBlock.hpp>` | `<libngui/text/unicode_block.hpp>` |
| `<libngui/Version.hpp>` | `<libngui/version.hpp>` |
| `<libngui/View.hpp>` | `<libngui/view.hpp>` |
| `<libngui/Window.hpp>` | `<libngui/window.hpp>` |
| `<libngui/WindowDecorator.hpp>` | `<libngui/look/window_decorator.hpp>` |
| `<libngui/details/Hey.hpp>` | `<libngui/remote/details/hey.hpp>` |
| `<libngui/gfx/Backend.hpp>` | `<libngui/gfx/extension/backend.hpp>` |
| `<libngui/gfx/BackendRegistry.hpp>` | `<libngui/gfx/backend_registry.hpp>` |
| `<libngui/gfx/Blend2DBackend.hpp>` | `<libngui/gfx/blend2d_backend.hpp>` |
| `<libngui/gfx/Canvas.hpp>` | `<libngui/gfx/canvas.hpp>` |
| `<libngui/gfx/Color.hpp>` | `<libngui/gfx/color.hpp>` |
| `<libngui/gfx/DisplayList.hpp>` | `<libngui/gfx/display_list.hpp>` |
| `<libngui/gfx/Dump.hpp>` | `<libngui/gfx/dump.hpp>` |
| `<libngui/gfx/DumpBackend.hpp>` | `<libngui/gfx/dump_backend.hpp>` |
| `<libngui/gfx/ExportBackend.hpp>` | `<libngui/gfx/export_backend.hpp>` |
| `<libngui/gfx/GlyphRun.hpp>` | `<libngui/gfx/glyph_run.hpp>` |
| `<libngui/gfx/ImageRegistry.hpp>` | `<libngui/gfx/image_registry.hpp>` |
| `<libngui/gfx/IntRect.hpp>` | `<libngui/gfx/int_rect.hpp>` |
| `<libngui/gfx/Line.hpp>` | `<libngui/gfx/line.hpp>` |
| `<libngui/gfx/LinearGradient.hpp>` | `<libngui/gfx/linear_gradient.hpp>` |
| `<libngui/gfx/NativeWindow.hpp>` | `<libngui/gfx/extension/native_window.hpp>` |
| `<libngui/gfx/Paint.hpp>` | `<libngui/gfx/paint.hpp>` |
| `<libngui/gfx/Path.hpp>` | `<libngui/gfx/path.hpp>` |
| `<libngui/gfx/PdfDocument.hpp>` | `<libngui/gfx/pdf_document.hpp>` |
| `<libngui/gfx/Point.hpp>` | `<libngui/gfx/point.hpp>` |
| `<libngui/gfx/RRect.hpp>` | `<libngui/gfx/rrect.hpp>` |
| `<libngui/gfx/Rect.hpp>` | `<libngui/gfx/rect.hpp>` |
| `<libngui/gfx/Region.hpp>` | `<libngui/gfx/region.hpp>` |
| `<libngui/gfx/Size.hpp>` | `<libngui/gfx/size.hpp>` |
| `<libngui/gfx/SkiaBackend.hpp>` | `<libngui/gfx/skia_backend.hpp>` |
| `<libngui/gfx/SvgExportBackend.hpp>` | `<libngui/gfx/svg_export_backend.hpp>` |
| `<libngui/platform/CpuPresenter.hpp>` | `<libngui/platform/cpu_presenter.hpp>` |
| `<libngui/platform/HeadlessPlatform.hpp>` | `<libngui/platform/headless_platform.hpp>` |
| `<libngui/platform/Platform.hpp>` | `<libngui/platform/extension/platform.hpp>` |
| `<libngui/platform/PlatformRegistry.hpp>` | `<libngui/platform/platform_registry.hpp>` |
| `<libngui/platform/SdlPlatform.hpp>` | `<libngui/platform/sdl_platform.hpp>` |
| `<libngui/svg/LunaSvgRenderer.hpp>` | `<libngui/svg/lunasvg_renderer.hpp>` |
| `<libngui/svg/MediaQueries.hpp>` | `<libngui/svg/media_queries.hpp>` |
| `<libngui/test/Driver.hpp>` | `<libngui/test/driver.hpp>` |
| `<libngui/test/GTest.hpp>` | `<libngui/test/gtest.hpp>` |
| `<libngui/test/Image.hpp>` | `<libngui/test/image.hpp>` |
| `<libngui/test/ImageCompare.hpp>` | `<libngui/test/image_compare.hpp>` |
| `<libngui/test/Lint.hpp>` | `<libngui/test/lint.hpp>` |
| `<libngui/test/LookCalls.hpp>` | `<libngui/test/look_calls.hpp>` |
| `<libngui/test/Render.hpp>` | `<libngui/test/render.hpp>` |
| `<libngui/test/Snapshot.hpp>` | `<libngui/test/snapshot.hpp>` |
| `<libngui/text/FontSource.hpp>` | `<libngui/text/font_source.hpp>` |
| `<libngui/text/FontTextSystem.hpp>` | `<libngui/text/font_text_system.hpp>` |

## Types by namespace

Every class, struct, enumeration and alias, without the nested ones; their members follow the rules of ADR-134.

### `ngui`

| Old | New |
|---|---|
| `ngui::BAccentColor` | `AccentColor` |
| `ngui::BAppInfo` | `AppInfo` |
| `ngui::BApplication` | `Application` |
| `ngui::BAutolock` | `Autolock` |
| `ngui::BBorderStyle` | `BorderStyle` |
| `ngui::BButtonWidth` | `ButtonWidth` |
| `ngui::BClipboard` | `Clipboard` |
| `ngui::Clock` | `Clock` |
| `ngui::BColorScheme` | `ColorScheme` |
| `ngui::BCommandKey` | `CommandKey` |
| `ngui::BCursor` | `Cursor` |
| `ngui::DrawEnvironment` | `DrawEnvironment` |
| `ngui::Error` | `Error` |
| `ngui::ErrorCode` | `ErrorCode` |
| `ngui::BEventMask` | `EventMask` |
| `ngui::BEventMaskFlags` | `EventMaskFlags` |
| `ngui::BFieldInfo` | `FieldInfo` |
| `ngui::BFilterResult` | `FilterResult` |
| `ngui::Flags` | `Flags` |
| `ngui::Flags` | `Flags` |
| `ngui::BHandler` | `Handler` |
| `ngui::BHashMarkLocation` | `HashMarkLocation` |
| `ngui::BHorizontalFollow` | `HorizontalFollow` |
| `ngui::BIconFlag` | `IconFlag` |
| `ngui::BIconFlags` | `IconFlags` |
| `ngui::BIconState` | `IconState` |
| `ngui::BInvoker` | `Invoker` |
| `ngui::BLocker` | `Locker` |
| `ngui::BLooper` | `Looper` |
| `ngui::ManualClock` | `ManualClock` |
| `ngui::BMessage` | `Message` |
| `ngui::BMessageDelivery` | `MessageDelivery` |
| `ngui::BMessageFilter` | `MessageFilter` |
| `ngui::BMessageRunner` | `MessageRunner` |
| `ngui::BMessageSource` | `MessageSource` |
| `ngui::BMessenger` | `Messenger` |
| `ngui::BMimeType` | `MimeType` |
| `ngui::BModifier` | `Modifier` |
| `ngui::BModifierFlags` | `ModifierFlags` |
| `ngui::BMouseTransit` | `MouseTransit` |
| `ngui::BMoveOnScreenFlag` | `MoveOnScreenFlag` |
| `ngui::BMoveOnScreenFlags` | `MoveOnScreenFlags` |
| `ngui::BNotification` | `Notification` |
| `ngui::BNotificationType` | `NotificationType` |
| `ngui::BPropertyInfo` | `PropertyInfo` |
| `ngui::BPropertyInfoEntry` | `PropertyInfoEntry` |
| `ngui::BPropertyValue` | `PropertyValue` |
| `ngui::BPropertyValueKind` | `PropertyValueKind` |
| `ngui::BRectTracking` | `RectTracking` |
| `ngui::BResizingMode` | `ResizingMode` |
| `ngui::BSnapshotOptions` | `SnapshotOptions` |
| `ngui::BSpecifier` | `Specifier` |
| `ngui::BCursorID` | `StandardCursor` |
| `ngui::SystemClock` | `SystemClock` |
| `ngui::BTypeCode` | `TypeCode` |
| `ngui::Underlying` | `Underlying` |
| `ngui::BVerticalFollow` | `VerticalFollow` |
| `ngui::BView` | `View` |
| `ngui::BViewBitmapTiling` | `ViewBitmapTiling` |
| `ngui::BViewFlag` | `ViewFlag` |
| `ngui::BViewFlags` | `ViewFlags` |
| `ngui::BWindow` | `Window` |
| `ngui::BWindowAlignment` | `WindowAlignment` |
| `ngui::BWindowAlignmentInfo` | `WindowAlignmentInfo` |
| `ngui::BWindowFeel` | `WindowFeel` |
| `ngui::BWindowFlag` | `WindowFlag` |
| `ngui::BWindowFlags` | `WindowFlags` |
| `ngui::BWindowFrames` | `WindowFrames` |
| `ngui::BWindowLook` | `WindowLook` |
| `ngui::BWindowType` | `WindowType` |

### `ngui::accessibility`

| Old | New |
|---|---|
| `ngui::AccessibleAction` | `AccessibleAction` |
| `ngui::AccessibleActions` | `AccessibleActions` |
| `ngui::AccessibleInfo` | `AccessibleInfo` |
| `ngui::AccessibleItem` | `AccessibleItem` |
| `ngui::AccessibleLive` | `AccessibleLive` |
| `ngui::AccessibleNode` | `AccessibleNode` |
| `ngui::AccessibleRole` | `AccessibleRole` |
| `ngui::AccessibleState` | `AccessibleState` |
| `ngui::AccessibleStates` | `AccessibleStates` |
| `ngui::AccessibleTextPosition` | `AccessibleTextPosition` |
| `ngui::AccessibleTextSelection` | `AccessibleTextSelection` |
| `ngui::AccessibleTree` | `AccessibleTree` |

### `ngui::details`

| Old | New |
|---|---|
| `ngui::LooperPort` | `LooperPort` |
| `ngui::MessageDelivery` | `MessageDelivery` |
| `ngui::PlatformEventMark` | `PlatformEventMark` |
| `ngui::WindowAccess` | `WindowAccess` |

### `ngui::gfx`

| Old | New |
|---|---|
| `ngui::gfx::ArcRecord` | `ArcRecord` |
| `ngui::gfx::BackendRegistry` | `BackendRegistry` |
| `ngui::BBitmap` | `Bitmap` |
| `ngui::gfx::Blend2DBackend` | `Blend2DBackend` |
| `ngui::gfx::Canvas` | `Canvas` |
| `ngui::gfx::clipping_rect` | `ClippingRect` |
| `ngui::gfx::Color` | `Color` |
| `ngui::BColorSpace` | `ColorSpace` |
| `ngui::gfx::DisplayList` | `DisplayList` |
| `ngui::gfx::DisplayListRef` | `DisplayListRef` |
| `ngui::gfx::DumpBackend` | `DumpBackend` |
| `ngui::gfx::DumpSurface` | `DumpSurface` |
| `ngui::gfx::ExportBackend` | `ExportBackend` |
| `ngui::gfx::ExportOptions` | `ExportOptions` |
| `ngui::gfx::FillRule` | `FillRule` |
| `ngui::gfx::FontId` | `FontId` |
| `ngui::gfx::GlyphRun` | `GlyphRun` |
| `ngui::gfx::GlyphRunRecord` | `GlyphRunRecord` |
| `ngui::gfx::GradientRecord` | `GradientRecord` |
| `ngui::gfx::GradientStop` | `GradientStop` |
| `ngui::BIconUtils` | `IconUtils` |
| `ngui::gfx::ImageHandle` | `ImageHandle` |
| `ngui::gfx::ImageRecord` | `ImageRecord` |
| `ngui::gfx::ImageRegistry` | `ImageRegistry` |
| `ngui::gfx::IntRect` | `IntRect` |
| `ngui::gfx::Line` | `Line` |
| `ngui::gfx::LinearGradient` | `LinearGradient` |
| `ngui::gfx::LinesRecord` | `LinesRecord` |
| `ngui::gfx::ListRecord` | `ListRecord` |
| `ngui::gfx::Op` | `Op` |
| `ngui::gfx::OpCode` | `OpCode` |
| `ngui::gfx::Paint` | `Paint` |
| `ngui::gfx::PaintRecord` | `PaintRecord` |
| `ngui::gfx::Path` | `Path` |
| `ngui::gfx::PathRecord` | `PathRecord` |
| `ngui::gfx::PathVerb` | `PathVerb` |
| `ngui::gfx::PdfDocument` | `PdfDocument` |
| `ngui::gfx::PdfExportBackend` | `PdfExportBackend` |
| `ngui::gfx::PdfOptions` | `PdfOptions` |
| `ngui::BPicture` | `Picture` |
| `ngui::gfx::Point` | `Point` |
| `ngui::gfx::PointsRecord` | `PointsRecord` |
| `ngui::BPolygon` | `Polygon` |
| `ngui::gfx::QuarterTurn` | `QuarterTurn` |
| `ngui::gfx::RRect` | `RRect` |
| `ngui::gfx::RRectRecord` | `RRectRecord` |
| `ngui::gfx::Radii` | `Radii` |
| `ngui::gfx::Rect` | `Rect` |
| `ngui::gfx::RectRecord` | `RectRecord` |
| `ngui::gfx::Region` | `Region` |
| `ngui::gfx::RingRecord` | `RingRecord` |
| `ngui::BShape` | `Shape` |
| `ngui::BShapeIterator` | `ShapeIterator` |
| `ngui::gfx::Size` | `Size` |
| `ngui::gfx::SkiaBackend` | `SkiaBackend` |
| `ngui::gfx::SvgExportBackend` | `SvgExportBackend` |
| `ngui::VectorIconRenderer` | `VectorIconRenderer` |

### `ngui::gfx::details`

| Old | New |
|---|---|
| `ngui::gfx::DisplayListBuilder` | `DisplayListBuilder` |

### `ngui::gfx::extension`

| Old | New |
|---|---|
| `ngui::gfx::Backend` | `Backend` |
| `ngui::gfx::Blending` | `Blending` |
| `ngui::gfx::Caps` | `Caps` |
| `ngui::gfx::CpuPixels` | `CpuPixels` |
| `ngui::gfx::NativeWindow` | `NativeWindow` |
| `ngui::gfx::PixelData` | `PixelData` |
| `ngui::gfx::PixelFormat` | `PixelFormat` |
| `ngui::gfx::Surface` | `Surface` |
| `ngui::gfx::SurfaceKind` | `SurfaceKind` |
| `ngui::gfx::SurfaceRef` | `SurfaceRef` |

### `ngui::layout`

| Old | New |
|---|---|
| `ngui::BAbstractLayout` | `AbstractLayout` |
| `ngui::BAbstractLayoutItem` | `AbstractLayoutItem` |
| `ngui::BAlignment` | `Alignment` |
| `ngui::BCardLayout` | `CardLayout` |
| `ngui::BCardView` | `CardView` |
| `ngui::BGridLayout` | `GridLayout` |
| `ngui::BGridView` | `GridView` |
| `ngui::BGroupLayout` | `GroupLayout` |
| `ngui::BGroupView` | `GroupView` |
| `ngui::BHorizontalAlignment` | `HorizontalAlignment` |
| `ngui::BLayout` | `Layout` |
| `ngui::BLayoutContext` | `LayoutContext` |
| `ngui::BLayoutContextListener` | `LayoutContextListener` |
| `ngui::BLayoutItem` | `LayoutItem` |
| `ngui::BLayoutUtils` | `LayoutUtils` |
| `ngui::BOrientation` | `Orientation` |
| `ngui::BSpaceLayoutItem` | `SpaceLayoutItem` |
| `ngui::BSplitView` | `SplitView` |
| `ngui::BTwoDimensionalLayout` | `TwoDimensionalLayout` |
| `ngui::BVerticalAlignment` | `VerticalAlignment` |

### `ngui::layout::builder`

| Old | New |
|---|---|
| `ngui::BLayoutBuilder::Base` | `Base` |
| `ngui::BLayoutBuilder::Base` | `Base` |
| `ngui::BLayoutBuilder::Cards` | `Cards` |
| `ngui::BLayoutBuilder::Cards` | `Cards` |
| `ngui::BLayoutBuilder::Grid` | `Grid` |
| `ngui::BLayoutBuilder::Grid` | `Grid` |
| `ngui::BLayoutBuilder::Group` | `Group` |
| `ngui::BLayoutBuilder::Group` | `Group` |
| `ngui::BLayoutBuilder::Menu` | `Menu` |
| `ngui::BLayoutBuilder::Menu` | `Menu` |
| `ngui::BLayoutBuilder::MenuItem` | `MenuItem` |
| `ngui::BLayoutBuilder::MenuItem` | `MenuItem` |
| `ngui::BLayoutBuilder::Split` | `Split` |
| `ngui::BLayoutBuilder::Split` | `Split` |

### `ngui::layout::details`

| Old | New |
|---|---|
| `ngui::BSplitLayout` | `SplitLayout` |
| `ngui::BViewLayoutItem` | `ViewLayoutItem` |

### `ngui::locale`

| Old | New |
|---|---|
| `ngui::BCatalog` | `Catalog` |
| `ngui::BDateFormat` | `DateFormat` |
| `ngui::BDateFormatStyle` | `DateFormatStyle` |
| `ngui::BLocaleRoster` | `LocaleRoster` |
| `ngui::BNumberFormat` | `NumberFormat` |
| `ngui::BTimeFormat` | `TimeFormat` |
| `ngui::BTimeFormatStyle` | `TimeFormatStyle` |

### `ngui::look`

| Old | New |
|---|---|
| `ngui::ArrowDirection` | `ArrowDirection` |
| `ngui::BackgroundType` | `BackgroundType` |
| `ngui::Border` | `Border` |
| `ngui::BorderFlags` | `BorderFlags` |
| `ngui::BColorWhich` | `ColorRole` |
| `ngui::ColorWellStyle` | `ColorWellStyle` |
| `ngui::ConformanceLevel` | `ConformanceLevel` |
| `ngui::ControlKind` | `ControlKind` |
| `ngui::ControlLook` | `ControlLook` |
| `ngui::ControlState` | `ControlState` |
| `ngui::ControlStateFlags` | `ControlStateFlags` |
| `ngui::DrawContext` | `DrawContext` |
| `ngui::FrameType` | `FrameType` |
| `ngui::Insets` | `Insets` |
| `ngui::KnobStyle` | `KnobStyle` |
| `ngui::ListKind` | `ListKind` |
| `ngui::LookFont` | `LookFont` |
| `ngui::LookFonts` | `LookFonts` |
| `ngui::LookInfo` | `LookInfo` |
| `ngui::LookPluginReport` | `LookPluginReport` |
| `ngui::LookRegistry` | `LookRegistry` |
| `ngui::LookSelection` | `LookSelection` |
| `ngui::Material` | `Material` |
| `ngui::OutlineRowLayout` | `OutlineRowLayout` |
| `ngui::Palette` | `Palette` |
| `ngui::TabBarLayout` | `TabBarLayout` |
| `ngui::WindowDecorator` | `WindowDecorator` |

### `ngui::platform`

| Old | New |
|---|---|
| `ngui::platform::HeadlessPlatform` | `HeadlessPlatform` |
| `ngui::platform::HeadlessWindow` | `HeadlessWindow` |
| `ngui::platform::PixelTarget` | `PixelTarget` |
| `ngui::platform::PlatformRegistry` | `PlatformRegistry` |
| `ngui::platform::SdlPlatform` | `SdlPlatform` |

### `ngui::platform::details`

| Old | New |
|---|---|
| `ngui::platform::sdl3::PlatformState` | `PlatformState` |

### `ngui::platform::extension`

| Old | New |
|---|---|
| `ngui::platform::AppMetadata` | `AppMetadata` |
| `ngui::platform::ClipboardData` | `ClipboardData` |
| `ngui::platform::CursorImage` | `CursorImage` |
| `ngui::platform::CursorShape` | `CursorSpec` |
| `ngui::platform::DisplayInfo` | `DisplayInfo` |
| `ngui::platform::DragItem` | `DragItem` |
| `ngui::platform::FileDialogResult` | `FileDialogResult` |
| `ngui::platform::FileDialogSpec` | `FileDialogSpec` |
| `ngui::platform::MaterialArea` | `MaterialArea` |
| `ngui::platform::NotificationSpec` | `NotificationSpec` |
| `ngui::platform::Platform` | `Platform` |
| `ngui::platform::PlatformWindow` | `PlatformWindow` |
| `ngui::platform::ShownFrame` | `ShownFrame` |
| `ngui::platform::SystemColorScheme` | `SystemColorScheme` |
| `ngui::platform::SystemMenuItem` | `SystemMenuItem` |
| `ngui::platform::WindowFrameArea` | `WindowFrameArea` |
| `ngui::platform::WindowFrameHit` | `WindowFrameHit` |
| `ngui::platform::WindowFrameLayout` | `WindowFrameLayout` |
| `ngui::platform::WindowSpec` | `WindowSpec` |

### `ngui::print`

| Old | New |
|---|---|
| `ngui::BPaper` | `Paper` |
| `ngui::BPrintJob` | `PrintJob` |
| `ngui::BPrintMargins` | `PrintMargins` |
| `ngui::BPrintOrientation` | `PrintOrientation` |
| `ngui::BPrintPage` | `PrintPage` |
| `ngui::BPrintService` | `PrintService` |
| `ngui::BPrintSettings` | `PrintSettings` |
| `ngui::BPrinterInfo` | `PrinterInfo` |
| `ngui::SkiaPrintOptions` | `SkiaPrintOptions` |
| `ngui::SkiaPrintService` | `SkiaPrintService` |

### `ngui::remote`

| Old | New |
|---|---|
| `ngui::remote::Client` | `Client` |
| `ngui::remote::Endpoint` | `Endpoint` |
| `ngui::RecordedEvent` | `RecordedEvent` |
| `ngui::RecordedWindow` | `RecordedWindow` |
| `ngui::Recording` | `Recording` |
| `ngui::RecordingStart` | `RecordingStart` |

### `ngui::remote::details`

| Old | New |
|---|---|
| `ngui::remote::detail::RemoteServer` | `RemoteServer` |

### `ngui::svg`

| Old | New |
|---|---|
| `ngui::svg::LunaSvgRenderer` | `LunaSvgRenderer` |

### `ngui::test`

| Old | New |
|---|---|
| `ngui::test::Driver` | `Driver` |
| `ngui::test::Image` | `Image` |
| `ngui::test::ImageComparison` | `ImageComparison` |
| `ngui::test::LintCheck` | `LintCheck` |
| `ngui::test::LintConfiguration` | `LintConfiguration` |
| `ngui::test::LintFinding` | `LintFinding` |
| `ngui::test::LintOptions` | `LintOptions` |
| `ngui::test::LintReport` | `LintReport` |
| `ngui::test::LintSeverity` | `LintSeverity` |
| `ngui::test::LookCall` | `LookCall` |
| `ngui::test::RasterizerComparison` | `RasterizerComparison` |
| `ngui::test::Rgba8` | `Rgba8` |
| `ngui::test::SnapshotKey` | `SnapshotKey` |
| `ngui::test::SnapshotOptions` | `SnapshotOptions` |
| `ngui::test::SnapshotOutcome` | `SnapshotOutcome` |
| `ngui::test::SnapshotResult` | `SnapshotResult` |
| `ngui::test::SnapshotSettings` | `SnapshotSettings` |
| `ngui::test::TestEnvironment` | `TestEnvironment` |
| `ngui::test::Tolerance` | `Tolerance` |
| `ngui::test::ViewRef` | `ViewRef` |
| `ngui::test::WindowRef` | `WindowRef` |

### `ngui::text`

| Old | New |
|---|---|
| `ngui::CodePointRange` | `CodePointRange` |
| `ngui::DirectionRun` | `DirectionRun` |
| `ngui::BEdgeInfo` | `EdgeInfo` |
| `ngui::BEscapementDelta` | `EscapementDelta` |
| `ngui::BFont` | `Font` |
| `ngui::BFontFace` | `FontFace` |
| `ngui::BFontFaceFlags` | `FontFaceFlags` |
| `ngui::FontFamilyStyle` | `FontFamilyStyle` |
| `ngui::FontFile` | `FontFile` |
| `ngui::FontHeight` | `FontHeight` |
| `ngui::text::FontLocation` | `FontLocation` |
| `ngui::BFontMetricMode` | `FontMetricMode` |
| `ngui::BFontMode` | `FontMode` |
| `ngui::BFontModeFlags` | `FontModeFlags` |
| `ngui::FontRole` | `FontRole` |
| `ngui::text::FontSource` | `FontSource` |
| `ngui::BFontSpacing` | `FontSpacing` |
| `ngui::FontSpec` | `FontSpec` |
| `ngui::text::FontTextSystem` | `FontTextSystem` |
| `ngui::ShapedFontRun` | `ShapedFontRun` |
| `ngui::ShapedText` | `ShapedText` |
| `ngui::text::SourceFont` | `SourceFont` |
| `ngui::TextBoundary` | `TextBoundary` |
| `ngui::TextBoundaryFlags` | `TextBoundaryFlags` |
| `ngui::TextDirection` | `TextDirection` |
| `ngui::TextLayout` | `TextLayout` |
| `ngui::TextLayoutOptions` | `TextLayoutOptions` |
| `ngui::TextStyleRun` | `TextStyleRun` |
| `ngui::TextSystem` | `TextSystem` |
| `ngui::TruncationMode` | `TruncationMode` |
| `ngui::BUnicodeBlock` | `UnicodeBlock` |
| `ngui::BUnicodeBlockRange` | `UnicodeBlockRange` |

### `ngui::widgets`

| Old | New |
|---|---|
| `ngui::BAbstractSpinner` | `AbstractSpinner` |
| `ngui::BAlert` | `Alert` |
| `ngui::BAlertType` | `AlertType` |
| `ngui::BBitmapColumn` | `BitmapColumn` |
| `ngui::BBitmapField` | `BitmapField` |
| `ngui::BButton` | `Button` |
| `ngui::BButtonSpacing` | `ButtonSpacing` |
| `ngui::BChannelControl` | `ChannelControl` |
| `ngui::BChannelSlider` | `ChannelSlider` |
| `ngui::BCheckBox` | `CheckBox` |
| `ngui::BColorControl` | `ColorControl` |
| `ngui::BColorControlLayout` | `ColorControlLayout` |
| `ngui::BColorWell` | `ColorWell` |
| `ngui::BColumn` | `Column` |
| `ngui::BColumnFlag` | `ColumnFlag` |
| `ngui::BColumnFlags` | `ColumnFlags` |
| `ngui::BColumnListView` | `ColumnListView` |
| `ngui::BColumnListViewColor` | `ColumnListViewColor` |
| `ngui::BColumnListViewFont` | `ColumnListViewFont` |
| `ngui::BControl` | `Control` |
| `ngui::BDateColumn` | `DateColumn` |
| `ngui::BDateField` | `DateField` |
| `ngui::BDecimalSpinner` | `DecimalSpinner` |
| `ngui::BField` | `Field` |
| `ngui::BFilePanel` | `FilePanel` |
| `ngui::BFilePanelButton` | `FilePanelButton` |
| `ngui::BFilePanelMode` | `FilePanelMode` |
| `ngui::GraphColumn` | `GraphColumn` |
| `ngui::BBox` | `GroupBox` |
| `ngui::BIntegerColumn` | `IntegerColumn` |
| `ngui::BIntegerField` | `IntegerField` |
| `ngui::BStringView` | `Label` |
| `ngui::BLatchType` | `LatchType` |
| `ngui::BListItem` | `ListItem` |
| `ngui::BListView` | `ListView` |
| `ngui::BListViewType` | `ListViewType` |
| `ngui::BMenu` | `Menu` |
| `ngui::BMenuBar` | `MenuBar` |
| `ngui::BMenuBarBorder` | `MenuBarBorder` |
| `ngui::BMenuField` | `MenuField` |
| `ngui::BMenuItem` | `MenuItem` |
| `ngui::BMenuLayout` | `MenuLayout` |
| `ngui::BNodeFlavor` | `NodeFlavor` |
| `ngui::BNodeFlavors` | `NodeFlavors` |
| `ngui::BOptionControl` | `OptionControl` |
| `ngui::BOptionPopUp` | `OptionPopUp` |
| `ngui::BOutlineListView` | `OutlineListView` |
| `ngui::BPictureButton` | `PictureButton` |
| `ngui::BPictureButtonBehavior` | `PictureButtonBehavior` |
| `ngui::BPopUpMenu` | `PopUpMenu` |
| `ngui::BPopUpOptions` | `PopUpOptions` |
| `ngui::BRadioButton` | `RadioButton` |
| `ngui::BRow` | `Row` |
| `ngui::BScrollBar` | `ScrollBar` |
| `ngui::BScrollBarInfo` | `ScrollBarInfo` |
| `ngui::BScrollBarStyle` | `ScrollBarStyle` |
| `ngui::BScrollView` | `ScrollView` |
| `ngui::BSeparatorView` | `Separator` |
| `ngui::BSeparatorItem` | `SeparatorItem` |
| `ngui::BSizeColumn` | `SizeColumn` |
| `ngui::BSizeField` | `SizeField` |
| `ngui::BSlider` | `Slider` |
| `ngui::BSpinner` | `Spinner` |
| `ngui::BSpinnerButtonStyle` | `SpinnerButtonStyle` |
| `ngui::BStatusBar` | `StatusBar` |
| `ngui::BStringColumn` | `StringColumn` |
| `ngui::BStringField` | `StringField` |
| `ngui::BStringItem` | `StringItem` |
| `ngui::BSwitch` | `Switch` |
| `ngui::BSystemPalette` | `SystemPalette` |
| `ngui::BTab` | `Tab` |
| `ngui::BTabPosition` | `TabPosition` |
| `ngui::BTabSide` | `TabSide` |
| `ngui::BTabView` | `TabView` |
| `ngui::BTextControl` | `TextField` |
| `ngui::BTextRun` | `TextRun` |
| `ngui::BTextRunArray` | `TextRunArray` |
| `ngui::BTextToolTip` | `TextToolTip` |
| `ngui::BTextView` | `TextView` |
| `ngui::BThumbStyle` | `ThumbStyle` |
| `ngui::BTitledColumn` | `TitledColumn` |
| `ngui::BToolTip` | `ToolTip` |
| `ngui::BToolTipManager` | `ToolTipManager` |
| `ngui::BUndoState` | `UndoState` |

### `ngui::widgets::details`

| Old | New |
|---|---|
| `ngui::ColumnRowView` | `ColumnRowView` |
| `ngui::ColumnTitleView` | `ColumnTitleView` |
| `ngui::detail::ControlIcon` | `ControlIcon` |
| `ngui::MenuTracker` | `MenuTracker` |
| `ngui::MenuTracking` | `MenuTracking` |
| `ngui::TextInput` | `TextInput` |
| `ngui::TextStyleBuffer` | `TextStyleBuffer` |
| `ngui::TextStyleRunEntry` | `TextStyleRunEntry` |
| `ngui::ToolTipPopup` | `ToolTipPopup` |
