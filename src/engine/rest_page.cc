#include "engine/rest_inside.h"

#include <array>
#include <atomic>
#include <fstream>
#include <map>
#include <numeric>
#include <set>
#include <vector>

#include "base/auto_reset.h"
#include "base/command_line.h"
#include "base/files/file_util.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/memory/shared_memory_switch.h"
#include "base/pickle.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/synchronization/waitable_event.h"
#include "engine/rest_ear.h"
#include "engine/rest_memory.h"

#include "base/debug/stack_trace.h"
#include "services/network/public/mojom/content_security_policy.mojom-blink.h"
#include "third_party/blink/public/common/messaging/message_port_channel.h"
#include "third_party/blink/public/common/messaging/message_port_descriptor.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event_target.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_html_document.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_node.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_window_properties.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_document.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_window.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/bindings/v8_dom_wrapper.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_context_data.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_isolate_data.h"
#include "third_party/blink/renderer/platform/bindings/v8_private_property.h"
#include "third_party/blink/renderer/bindings/core/v8/frozen_array.h"
#include "third_party/blink/renderer/bindings/core/v8/js_event_handler.h"
#include "third_party/blink/renderer/bindings/core/v8/js_event_handler_for_content_attribute.h"
#include "third_party/blink/renderer/bindings/core/v8/js_event_listener.h"
#include "third_party/blink/renderer/bindings/core/v8/script_custom_element_definition.h"
#include "third_party/blink/renderer/bindings/core/v8/script_custom_element_definition_data.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise_resolver.h"
#include "third_party/blink/renderer/bindings/core/v8/script_state_impl.h"
#include "third_party/blink/renderer/bindings/core/v8/serialization/serialized_script_value.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_abort_controller.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_abort_signal.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_blob.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_message_port.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_worker.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_context_snapshot.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_create_html_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_create_script_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_create_url_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_css_style_sheet_init.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_adopted_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_attribute_changed_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_constructor.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_form_associated_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_form_disabled_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_form_state_restore_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_element_tool_fill_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_custom_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_error_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event_listener.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_frame_request_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_initializer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_intersection_observer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_intersection_observer_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_intersection_observer_delegate.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_message_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_mutation_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_mutation_observer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_observable_array_css_style_sheet.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_performance_mark.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_performance_measure.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_performance_observer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_performance_observer_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_pop_state_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_reporting_observer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_reporting_observer_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_reporting_observer_options.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_resize_observer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_resize_observer_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_resize_observer_options.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_response.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_response_init.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_throw_dom_exception.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_trusted_type_policy.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_trusted_type_policy_options.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_union_arraybuffer_string.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_void_function.h"
#include "third_party/blink/renderer/bindings/core/v8/window_proxy_manager.h"
#include "third_party/blink/renderer/bindings/core/v8/worker_or_worklet_script_controller.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_media_session_action.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_media_session_action_handler.h"
#include "third_party/blink/renderer/core/animation/animation.h"
#include "third_party/blink/renderer/core/animation/document_animations.h"
#include "third_party/blink/renderer/core/css/css_computed_style_declaration.h"
#include "third_party/blink/renderer/core/css/css_rule.h"
#include "third_party/blink/renderer/core/css/css_style_declaration.h"
#include "third_party/blink/renderer/core/css/css_style_sheet.h"
#include "third_party/blink/renderer/core/css/cssom/computed_style_property_map.h"
#include "third_party/blink/renderer/core/css/cssom/element_computed_style_map.h"
#include "third_party/blink/renderer/core/css/font_face.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_font_face_set_load_status.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_property_definition.h"
#include "third_party/blink/renderer/core/svg/animation/smil_time_container.h"
#include "third_party/blink/renderer/core/svg/svg_svg_element.h"
#include "third_party/blink/renderer/core/svg/svg_animation_element.h"
#include "third_party/blink/renderer/core/fileapi/file_list.h"
#include "third_party/blink/renderer/core/html/html_slot_element.h"
#include "third_party/blink/renderer/core/html/forms/html_select_element.h"
#include "third_party/blink/renderer/core/html/forms/html_output_element.h"
#include "third_party/blink/renderer/core/css/property_registry.h"
#include "third_party/blink/renderer/core/css/property_registration.h"
#include "third_party/blink/renderer/core/css/css_syntax_definition.h"
#include "third_party/blink/renderer/core/css/media_list.h"
#include "third_party/blink/renderer/core/html/forms/validity_state.h"
#include "third_party/blink/renderer/core/loader/resource/css_style_sheet_resource.h"
#include "third_party/blink/renderer/platform/loader/fetch/resource.h"
#include "third_party/blink/renderer/core/fileapi/blob.h"
#include "third_party/blink/renderer/platform/blob/blob_data.h"
#include "third_party/blink/renderer/platform/loader/fetch/resource_fetcher.h"
#include "third_party/blink/renderer/core/fileapi/public_url_manager.h"
#include "third_party/blink/renderer/core/css/font_face_set_document.h"
#include "third_party/blink/renderer/core/css/inline_css_style_declaration.h"
#include "third_party/blink/renderer/core/css/style_sheet_contents.h"
#include "third_party/blink/renderer/core/dom/abort_controller.h"
#include "third_party/blink/renderer/core/dom/abort_signal.h"
#include "third_party/blink/renderer/core/dom/abort_signal_composition_manager.h"
#include "third_party/blink/renderer/core/dom/attr.h"
#include "third_party/blink/renderer/core/dom/cdata_section.h"
#include "third_party/blink/renderer/core/dom/class_collection.h"
#include "third_party/blink/renderer/core/dom/comment.h"
#include "third_party/blink/renderer/core/dom/document_fragment.h"
#include "third_party/blink/renderer/core/dom/document_type.h"
#include "third_party/blink/renderer/core/dom/dom_implementation.h"
#include "third_party/blink/renderer/core/dom/dom_string_map.h"
#include "third_party/blink/renderer/core/dom/dom_token_list.h"
#include "third_party/blink/renderer/core/dom/element_traversal.h"
#include "third_party/blink/renderer/core/dom/events/add_event_listener_options_resolved.h"
#include "third_party/blink/renderer/core/dom/events/custom_event.h"
#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/blink/renderer/core/dom/events/registered_event_listener.h"
#include "third_party/blink/renderer/core/dom/live_node_list.h"
#include "third_party/blink/renderer/core/dom/mutation_observer.h"
#include "third_party/blink/renderer/core/dom/mutation_observer_registration.h"
#include "third_party/blink/renderer/core/dom/mutation_record.h"
#include "third_party/blink/renderer/core/dom/name_node_list.h"
#include "third_party/blink/renderer/core/dom/named_node_map.h"
#include "third_party/blink/renderer/core/dom/node_list.h"
#include "third_party/blink/renderer/core/dom/node_lists_node_data.h"
#include "third_party/blink/renderer/core/dom/range.h"
#include "third_party/blink/renderer/core/dom/scripted_animation_controller.h"
#include "third_party/blink/renderer/core/dom/shadow_root.h"
#include "third_party/blink/renderer/core/dom/space_split_string_wrapper.h"
#include "third_party/blink/renderer/core/dom/static_node_list.h"
#include "third_party/blink/renderer/core/dom/tag_collection.h"
#include "third_party/blink/renderer/core/dom/template_content_document_fragment.h"
#include "third_party/blink/renderer/core/dom/text.h"
#include "third_party/blink/renderer/core/dom/xml_document.h"
#include "third_party/blink/renderer/core/editing/dom_selection.h"
#include "third_party/blink/renderer/core/events/error_event.h"
#include "third_party/blink/renderer/core/events/message_event.h"
#include "third_party/blink/renderer/core/execution_context/agent.h"
#include "third_party/blink/renderer/core/events/pop_state_event.h"
#include "third_party/blink/renderer/core/events/progress_event.h"
#include "third_party/blink/renderer/core/fetch/fetch_header_list.h"
#include "third_party/blink/renderer/core/fetch/fetch_later_result.h"
#include "third_party/blink/renderer/core/fetch/fetch_response_data.h"
#include "third_party/blink/renderer/core/fetch/response.h"
#include "third_party/blink/renderer/core/fileapi/file_reader.h"
#include "third_party/blink/renderer/core/frame/csp/content_security_policy.h"
#include "third_party/blink/renderer/core/frame/dom_visual_viewport.h"
#include "third_party/blink/renderer/core/frame/history.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_performance_timing_confidence_value.h"
#include "third_party/blink/renderer/core/timing/performance_timing_confidence.h"
#include "third_party/blink/renderer/core/navigation_api/navigation_activation.h"
#include "third_party/blink/renderer/core/navigation_api/navigation_api.h"
#include "third_party/blink/renderer/core/navigation_api/navigation_history_entry.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/frame/location.h"
#include "third_party/blink/renderer/core/frame/navigator.h"
#include "third_party/blink/renderer/core/frame/reporting_context.h"
#include "third_party/blink/renderer/core/frame/reporting_observer.h"
#include "third_party/blink/renderer/core/frame/screen.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/geometry/dom_rect_read_only.h"
#include "third_party/blink/renderer/core/html/canvas/canvas_rendering_context.h"
#include "third_party/blink/renderer/core/html/canvas/html_canvas_element.h"
#include "third_party/blink/renderer/core/html/custom/custom_element_registry.h"
#include "third_party/blink/renderer/core/html/custom/element_internals.h"
#include "third_party/blink/renderer/core/html/forms/form_controller.h"
#include "third_party/blink/renderer/core/html/forms/html_input_element.h"
#include "third_party/blink/renderer/core/html/forms/html_text_area_element.h"
#include "third_party/blink/renderer/core/html/forms/labels_node_list.h"
#include "third_party/blink/renderer/core/html/forms/listed_element.h"
#include "third_party/blink/renderer/core/html/forms/radio_node_list.h"
#include "third_party/blink/renderer/core/html/forms/text_control_element.h"
#include "third_party/blink/renderer/core/html/html_collection.h"
#include "third_party/blink/renderer/core/html/html_dialog_element.h"
#include "third_party/blink/renderer/core/html/html_document.h"
#include "third_party/blink/renderer/core/html/html_frame_element_base.h"
#include "third_party/blink/renderer/core/html/html_frame_owner_element.h"
#include "third_party/blink/renderer/core/html/html_iframe_element.h"
#include "third_party/blink/renderer/core/html/html_link_element.h"
#include "third_party/blink/renderer/core/html/html_style_element.h"
#include "third_party/blink/renderer/core/html/html_tag_collection.h"
#include "third_party/blink/renderer/core/html/html_template_element.h"
#include "third_party/blink/renderer/core/html/media/html_media_element.h"
#include "third_party/blink/renderer/core/html/track/html_track_element.h"
#include "third_party/blink/renderer/core/html/track/loadable_text_track.h"
#include "third_party/blink/renderer/core/html/track/text_track.h"
#include "third_party/blink/renderer/core/html/track/text_track_list.h"
#include "third_party/blink/renderer/core/intersection_observer/intersection_observation.h"
#include "third_party/blink/renderer/core/intersection_observer/intersection_observer.h"
#include "third_party/blink/renderer/core/intersection_observer/intersection_observer_controller.h"
#include "third_party/blink/renderer/core/intersection_observer/intersection_observer_entry.h"
#include "third_party/blink/renderer/core/layout/layout_box.h"
#include "third_party/blink/renderer/core/loader/document_load_timing.h"
#include "third_party/blink/renderer/core/loader/document_loader.h"
#include "third_party/blink/renderer/core/loader/history_item.h"
#include "third_party/blink/renderer/core/loader/modulescript/module_script_creation_params.h"
#include "third_party/blink/renderer/core/messaging/message_channel.h"
#include "third_party/blink/renderer/core/messaging/message_port.h"
#include "third_party/blink/renderer/modules/cache_storage/cache.h"
#include "third_party/blink/renderer/core/page/frame_tree.h"
#include "third_party/blink/renderer/core/page/page.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/core/paint/timing/paint_timing.h"
#include "third_party/blink/renderer/core/resize_observer/resize_observation.h"
#include "third_party/blink/renderer/core/resize_observer/resize_observer.h"
#include "third_party/blink/renderer/core/resize_observer/resize_observer_controller.h"
#include "third_party/blink/renderer/core/resize_observer/resize_observer_entry.h"
#include "third_party/blink/renderer/core/resize_observer/resize_observer_size.h"
#include "third_party/blink/renderer/core/script/js_module_script.h"
#include "third_party/blink/renderer/core/script/modulator.h"
#include "third_party/blink/renderer/core/script/module_import_meta.h"
#include "third_party/blink/renderer/core/script/module_record_resolver_impl.h"
#include "third_party/blink/renderer/core/script/script_element_base.h"
#include "third_party/blink/renderer/core/script/script_loader.h"
#include "third_party/blink/renderer/core/svg/svg_animated_length.h"
#include "third_party/blink/renderer/core/svg/svg_animated_string.h"
#include "third_party/blink/renderer/core/svg/svg_element.h"
#include "third_party/blink/renderer/core/timing/animation_frame_timing_info.h"
#include "third_party/blink/renderer/core/timing/dom_window_performance.h"
#include "third_party/blink/renderer/core/timing/largest_contentful_paint.h"
#include "third_party/blink/renderer/core/timing/layout_shift.h"
#include "third_party/blink/renderer/core/timing/layout_shift_attribution.h"
#include "third_party/blink/renderer/core/timing/performance_event_timing.h"
#include "third_party/blink/renderer/core/timing/performance_long_animation_frame_timing.h"
#include "third_party/blink/renderer/core/timing/performance_long_task_timing.h"
#include "third_party/blink/renderer/core/timing/performance_mark.h"
#include "third_party/blink/renderer/core/timing/performance_measure.h"
#include "third_party/blink/renderer/core/timing/performance_navigation_timing.h"
#include "third_party/blink/renderer/core/timing/performance_observer.h"
#include "third_party/blink/renderer/core/timing/performance_paint_timing.h"
#include "third_party/blink/renderer/core/timing/performance_resource_timing.h"
#include "third_party/blink/renderer/core/timing/performance_script_timing.h"
#include "third_party/blink/renderer/core/timing/performance_server_timing.h"
#include "third_party/blink/renderer/core/timing/performance_user_timing.h"
#include "third_party/blink/renderer/core/timing/task_attribution_timing.h"
#include "third_party/blink/renderer/core/timing/visibility_state_entry.h"
#include "third_party/blink/renderer/core/timing/window_performance.h"
#include "third_party/blink/renderer/core/timing/worker_global_scope_performance.h"
#include "third_party/blink/renderer/core/trustedtypes/global_trusted_types.h"
#include "third_party/blink/renderer/core/trustedtypes/trusted_html.h"
#include "third_party/blink/renderer/core/trustedtypes/trusted_script.h"
#include "third_party/blink/renderer/core/trustedtypes/trusted_script_url.h"
#include "third_party/blink/renderer/core/trustedtypes/trusted_type_policy.h"
#include "third_party/blink/renderer/core/trustedtypes/trusted_type_policy_factory.h"
#include "third_party/blink/renderer/core/workers/dedicated_worker.h"
#include "third_party/blink/renderer/core/workers/dedicated_worker_messaging_proxy.h"
#include "third_party/blink/renderer/core/workers/worker_global_scope.h"
#include "third_party/blink/renderer/core/workers/worker_location.h"
#include "third_party/blink/renderer/core/workers/worker_navigator.h"
#include "third_party/blink/renderer/core/workers/worker_thread.h"
#include "third_party/blink/renderer/core/xmlhttprequest/xml_http_request.h"
#include "third_party/blink/renderer/modules/canvas/canvas2d/canvas_rendering_context_2d.h"
#include "third_party/blink/renderer/modules/crypto/crypto.h"
#include "third_party/blink/renderer/modules/crypto/global_crypto.h"
#include "third_party/blink/renderer/modules/indexeddb/idb_request.h"
#include "third_party/blink/renderer/modules/indexeddb/idb_transaction.h"
#include "third_party/blink/renderer/modules/locks/lock_manager.h"
#include "third_party/blink/renderer/modules/mediasession/media_metadata.h"
#include "third_party/blink/renderer/modules/mediasession/media_session.h"
#include "third_party/blink/renderer/modules/notifications/notification.h"
#include "third_party/blink/renderer/modules/service_worker/service_worker_container.h"
#include "third_party/blink/renderer/modules/wake_lock/wake_lock_sentinel.h"
#include "third_party/blink/renderer/core/scheduler/idle_deadline.h"
#include "third_party/blink/renderer/core/html/media/html_video_element.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_video_frame_request_callback.h"
#include "third_party/blink/renderer/modules/video_rvfc/video_frame_request_callback_collection.h"
#include "third_party/blink/renderer/modules/video_rvfc/video_frame_callback_requester_impl.h"
#include "third_party/blink/renderer/core/streams/readable_byte_stream_controller.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_security_policy_violation_event_init.h"
#include "third_party/blink/renderer/core/frame/csp/csp_violation_report_body.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_animation.h"
#include "third_party/blink/renderer/core/html/track/text_track_cue_list.h"
#include "third_party/blink/renderer/core/html/media/media_error.h"
#include "third_party/blink/renderer/platform/media/web_media_player_impl.h"
#include "third_party/blink/renderer/modules/mediasource/same_thread_media_source_attachment.h"
#include "third_party/blink/renderer/modules/mediasource/attachment_creation_pass_key_provider.h"
#include "third_party/blink/renderer/core/fileapi/url_file_api.h"
#include "third_party/blink/renderer/modules/mediasource/url_media_source.h"
#include "third_party/blink/renderer/modules/mediasource/source_buffer_list.h"
#include "third_party/blink/renderer/modules/mediasource/source_buffer.h"
#include "third_party/blink/renderer/modules/mediasource/same_thread_media_source_tracer.h"
#include "third_party/blink/renderer/modules/mediasource/media_source_registry_impl.h"
#include "third_party/blink/renderer/modules/mediasource/media_source.h"
#include "third_party/blink/renderer/core/html/media/media_source_attachment.h"
#include "third_party/blink/renderer/core/offscreencanvas/offscreen_canvas.h"
#include "third_party/blink/renderer/core/dom/tree_walker.h"
#include "third_party/blink/renderer/core/dom/node_iterator.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_tree_walker.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_node_iterator.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_node_filter.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_union_cssnumericvalue_double.h"
#include "third_party/blink/renderer/core/dom/pseudo_element.h"
#include "third_party/blink/renderer/core/svg/svg_image_element.h"
#include "third_party/blink/renderer/core/html/html_script_element.h"
#include "third_party/blink/renderer/core/svg/svg_script_element.h"
#include "third_party/blink/renderer/core/html/html_image_element.h"
#include "third_party/blink/renderer/core/animation/element_animations.h"
#include "third_party/blink/renderer/core/animation/css/css_animations.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_set.h"
#include "third_party/blink/renderer/core/frame/external.h"
#include "third_party/blink/renderer/modules/screen_orientation/screen_orientation.h"
#include "third_party/blink/renderer/modules/screen_orientation/screen_screen_orientation.h"
#include "third_party/blink/renderer/core/animation/css/css_animation.h"
#include "third_party/blink/renderer/core/animation/keyframe_effect.h"
#include "third_party/blink/renderer/core/animation/keyframe_effect_model.h"
#include "third_party/blink/renderer/core/animation/document_timeline.h"
#include "third_party/blink/renderer/core/dom/dom_string_list.h"
#include "third_party/blink/renderer/core/frame/deprecation/deprecation_report_body.h"
#include "third_party/blink/renderer/core/frame/intervention_report_body.h"
#include "third_party/blink/renderer/core/frame/permissions_policy_violation_report_body.h"
#include "third_party/blink/renderer/core/frame/report.h"
#include "third_party/blink/renderer/core/geolocation/geo_notifier_v8.h"
#include "third_party/blink/renderer/core/geolocation/geolocation.h"
#include "third_party/blink/renderer/core/geolocation/geolocation_watchers.h"
#include "third_party/blink/renderer/core/html/time_ranges.h"
#include "third_party/blink/renderer/core/timing/performance_element_timing.h"
#include "third_party/blink/renderer/modules/keyboard/keyboard_layout_map.h"
#include "third_party/blink/renderer/modules/presentation/presentation_availability.h"
#include "third_party/blink/renderer/modules/presentation/presentation_request.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_position_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_position_error_callback.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_position_options.h"
#include "third_party/blink/renderer/core/streams/miscellaneous_operations.h"
#include "third_party/blink/renderer/core/streams/queue_with_sizes.h"
#include "third_party/blink/renderer/core/streams/read_request.h"
#include "third_party/blink/renderer/core/streams/readable_stream.h"
#include "third_party/blink/renderer/core/streams/readable_stream_default_controller.h"
#include "third_party/blink/renderer/core/streams/readable_stream_default_reader.h"
#include "third_party/blink/renderer/core/streams/stream_algorithms.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_readable_stream.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_readable_stream_default_controller.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_readable_stream_default_reader.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_readable_stream_read_result.h"
#include "third_party/blink/renderer/modules/websockets/close_event.h"
#include "third_party/blink/renderer/modules/websockets/dom_websocket.h"
#include "third_party/blink/renderer/platform/bindings/active_script_wrappable_base.h"
#include "third_party/blink/renderer/platform/bindings/active_script_wrappable_manager.h"
#include "third_party/blink/renderer/platform/bindings/dom_data_store.h"
#include "third_party/blink/renderer/platform/bindings/script_forbidden_scope.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_object_constructor.h"
#include "third_party/blink/renderer/platform/heap/thread_state.h"
#include "third_party/blink/renderer/platform/scheduler/public/post_cross_thread_task.h"
#include "third_party/blink/renderer/platform/wtf/cross_thread_functional.h"
#include "third_party/blink/renderer/platform/wtf/shared_buffer.h"

namespace blink {

namespace {

constexpr char kRest[] = "rest";

std::atomic<bool> g_broken{false};

struct Odds {
  int count = 0;
  int soon = 0;

  void Add() { ++count; }
  void Soon() {
    ++soon;
    Add();
  }
  bool passes() const { return count == soon; }
  void Take(const Odds& more) { count += more.count; }
  bool empty() const { return !count; }
};

struct WakingHere {
  WakingHere() { v8::Waking(true); }
  ~WakingHere() { v8::Waking(false); }
};

void Even(std::string& all) {
  all.append((16 - all.size() % 16) % 16, 0);
}
void Number(std::string& all, uint64_t n) {
  UNSAFE_BUFFERS(all.append(reinterpret_cast<const char*>(&n), 8));
}

std::string Part(const base::Pickle& head, const v8::StartupData& memory) {
  std::string all;
  all.reserve(48 + head.size() + memory.raw_size);
  Number(all, head.size());
  Number(all, 0);
  all.append(head.AsStringView());
  Even(all);
  UNSAFE_BUFFERS(all.append(memory.data, memory.raw_size));
  delete[] memory.data;
  return all;
}

std::string Pack(const std::vector<std::string>& parts) {
  std::string all;
  size_t size = 64;
  for (const auto& one : parts)
    size += one.size() + 24;
  all.reserve(size);
  Number(all, v8::Kind());
  Number(all, parts.size());
  for (const auto& one : parts)
    Number(all, one.size());
  Even(all);
  for (const auto& one : parts) {
    all.append(one);
    Even(all);
  }
  return all;
}

const std::vector<std::string_view>& Given() {
  static const base::NoDestructor<std::vector<std::string_view>> all([] {
    std::vector<std::string_view> parts;
    const base::CommandLine& line = *base::CommandLine::ForCurrentProcess();
    if (!line.HasSwitch(kRest))
      return parts;
    auto region = base::shared_memory::ReadOnlySharedMemoryRegionFrom(
        line.GetSwitchValueASCII(kRest));
    if (!region.has_value())
      return parts;
    static const base::NoDestructor<base::ReadOnlySharedMemoryMapping> place(
        region->Map());
    if (!place->IsValid())
      return parts;
    const std::string_view bytes =
        base::as_string_view(base::span<const uint8_t>(*place));
    const auto number = [&](size_t n) {
      uint64_t one = 0;
      if ((n + 1) * 8 <= bytes.size())
        UNSAFE_BUFFERS(memcpy(&one, bytes.data() + n * 8, 8));
      return one;
    };
    const uint64_t count = number(1);
    if (number(0) != v8::Kind() || !count || count > 256) {
      return parts;
    }
    size_t at = (16 + count * 8 + 15) & ~size_t{15};
    for (uint64_t n = 0; n < count; ++n) {
      const uint64_t size = number(2 + n);
      if (size > bytes.size() || at > bytes.size() - size) {
        parts.clear();
        break;
      }
      parts.push_back(bytes.substr(at, size));
      at = (at + size + 15) & ~size_t{15};
    }
    return parts;
  }());
  return *all;
}

bool g_spent = false;
base::OnceCallback<void(std::string, bool)>& Wanting() {
  static base::NoDestructor<base::OnceCallback<void(std::string, bool)>> done;
  return *done;
}
void LetWorkersGo();
void Finish(std::string all) {
  LetWorkersGo();
  if (Wanting())
    std::move(Wanting()).Run(std::move(all), g_spent);
}

base::OnceCallback<void(bool)>& Awaiting() {
  static base::NoDestructor<base::OnceCallback<void(bool)>> done;
  return *done;
}
std::optional<bool> g_woken;
void Woken(bool good) {
  if (g_woken)
    return;
  g_woken = good;
  if (Awaiting())
    std::move(Awaiting()).Run(good);
}

class Ends final : public MessagePortDescriptor::InstrumentationDelegate {
 public:
  static Ends& Get() {
    static base::NoDestructor<Ends> all;
    return *all;
  }
  base::UnguessableToken Other(const base::UnguessableToken& one) {
    base::AutoLock lock(lock_);
    const auto at = other_.find(one);
    return at == other_.end() ? base::UnguessableToken() : at->second;
  }
  void NotifyMessagePortPairCreated(const base::UnguessableToken& a,
                                    const base::UnguessableToken& b) override {
    base::AutoLock lock(lock_);
    other_[a] = b;
    other_[b] = a;
  }
  void NotifyMessagePortAttached(const base::UnguessableToken&,
                                 uint64_t,
                                 ExecutionContext*) override {}
  void NotifyMessagePortAttachedToEmbedder(const base::UnguessableToken&,
                                           uint64_t) override {}
  void NotifyMessagePortDetached(const base::UnguessableToken&,
                                 uint64_t) override {}
  void NotifyMessagePortDestroyed(const base::UnguessableToken& one,
                                  uint64_t) override {
    base::AutoLock lock(lock_);
    const auto at = other_.find(one);
    if (at == other_.end())
      return;
    other_.erase(at->second);
    other_.erase(one);
  }

 private:
  base::Lock lock_;
  std::map<base::UnguessableToken, base::UnguessableToken> other_;
};

std::map<const void*, std::string>& LoadThis() {
  static base::NoDestructor<std::map<const void*, std::string>> all;
  return *all;
}

base::UnguessableToken OtherEnd(const base::UnguessableToken& one) {
  return Ends::Get().Other(one);
}

}

using TimedOnes = GCedHeapHashSet<WeakMember<const Element>>;
TimedOnes& TimedBefore() {
  static base::NoDestructor<Persistent<TimedOnes>> all(
      MakeGarbageCollected<TimedOnes>());
  return **all;
}
bool WasTimed(const Element* element) {
  return element && TimedBefore().Contains(element);
}

Node* FilmNode(int n);

int FlowAsks(v8::Isolate*,
             StreamAlgorithm*,
             std::array<v8::Local<v8::Value>, 3>&);
int FlowMeasures(v8::Isolate*, StrategySizeAlgorithm*, v8::Local<v8::Value>&);
bool FlowOwes(ReadableStreamDefaultReader*,
              std::vector<ScriptPromiseResolverBase*>&);
void FlowOwe(ReadableStreamDefaultReader*,
             ScriptPromiseResolver<ReadableStreamReadResult>*);

namespace {

template <typename Tag, auto M>
struct Rob {
  friend auto Get(Tag) { return M; }
};
#define ROB(Tag, Class, member) \
  struct Tag {                  \
    friend auto Get(Tag);       \
  };                            \
  template struct Rob<Tag, &Class::member>;
struct Constructors {
  friend auto Get(Constructors);
};
template struct Rob<Constructors, &V8PerContextData::constructor_map_>;
struct Plates {
  friend auto Get(Plates);
};
template struct Rob<Plates, &V8PerContextData::wrapper_boilerplates_>;
struct Compiled {
  friend auto Get(Compiled);
};
template struct Rob<Compiled, &JSEventHandler::event_handler_>;
struct LocksHeld {
  friend auto Get(LocksHeld);
};
template struct Rob<LocksHeld, &LockManager::held_locks_>;
struct LocksAsked {
  friend auto Get(LocksAsked);
};
template struct Rob<LocksAsked, &LockManager::pending_requests_>;

bool HasLocks(NavigatorBase* navigator) {
  LockManager* locks =
      navigator ? Supplement<NavigatorBase>::From<LockManager>(*navigator)
                : nullptr;
  return locks && (!(locks->*Get(LocksHeld())).empty() ||
                   !(locks->*Get(LocksAsked())).empty());
}
struct ActiveAll {
  friend auto Get(ActiveAll);
};
template struct Rob<ActiveAll,
                    &ActiveScriptWrappableManager::active_script_wrappables_>;
struct ActiveOnes {
  friend auto Get(ActiveOnes);
};
template struct Rob<ActiveOnes, &ThreadState::active_script_wrappable_manager_>;
struct ProxyState {
  friend auto Get(ProxyState);
};
template struct Rob<ProxyState, &WindowProxy::lifecycle_>;
struct LidsOf {
  friend auto Get(LidsOf);
};
template struct Rob<LidsOf, &Document::template_document_>;
struct EarsOf {
  friend auto Get(EarsOf);
};
template struct Rob<EarsOf, &EventTarget::data_>;
struct StateFor {
  friend auto Get(StateFor);
};
template struct Rob<StateFor, &ScriptStateImpl::execution_context_>;
struct OtherPlans {
  friend auto Get(OtherPlans);
};
struct MainPlans {
  friend auto Get(MainPlans);
};
template struct Rob<MainPlans,
                    &V8PerIsolateData::v8_template_map_for_main_world_>;
template struct Rob<OtherPlans,
                    &V8PerIsolateData::v8_template_map_for_non_main_worlds_>;
struct WorkerPlace {
  friend auto Get(WorkerPlace);
};
template struct Rob<WorkerPlace, &WorkerLocation::url_>;
struct Painted {
  friend auto Get(Painted);
};
template struct Rob<Painted, &PaintTiming::paint_details_>;
struct Proxy {
  friend auto Get(Proxy);
};
template struct Rob<Proxy, &WindowProxy::global_proxy_>;
struct GivenOf {
  friend auto Get(GivenOf);
};
template struct Rob<GivenOf, &TreeScope::adopted_style_sheets_>;
struct Wrapper {
  friend auto Get(Wrapper);
};
template struct Rob<Wrapper, &ScriptWrappable::wrapper_>;
struct Names {
  friend auto Get(Names);
};
template struct Rob<Names, &V8PerIsolateData::private_property_>;
struct NameMap {
  friend auto Get(NameMap);
};
template struct Rob<NameMap, &V8PrivateProperty::symbol_map_>;

int64_t Away(const void* at) {
  return reinterpret_cast<intptr_t>(at) - static_cast<intptr_t>(v8::Start());
}
template <typename T>
T* Here(int64_t away) {
  return reinterpret_cast<T*>(away + static_cast<intptr_t>(v8::Start()));
}
void KeepDirect(v8::Isolate* isolate, base::Pickle& out) {
  const auto all = v8::Direct(isolate);
  out.WriteInt(all.size());
  for (const void* at : all) {
    auto* const* table = static_cast<const void* const*>(at);
    out.WriteInt64(Away(at));
    UNSAFE_BUFFERS(out.WriteInt64(Away(table[0])));
    UNSAFE_BUFFERS(out.WriteInt64(Away(table[1])));
  }
}

std::u16string U(const String& s) {
  std::u16string out(s.length(), 0);
  for (unsigned n = 0; n < s.length(); ++n)
    out[n] = s[n];
  return out;
}
void Put(base::Pickle& out, const String& s) {
  out.WriteBool(s.IsNull());
  out.WriteString16(U(s));
}
bool Take(base::PickleIterator& in, String& s) {
  bool null;
  std::u16string t;
  if (!in.ReadBool(&null) || !in.ReadString16(&t))
    return false;
  s = null ? String()
           : String(base::span<const UChar>(
                 reinterpret_cast<const UChar*>(t.data()), t.size()));
  return true;
}
int TakeInt(base::PickleIterator& in) {
  int n = 0;
  CHECK(in.ReadInt(&n));
  return n;
}

constexpr int kSingle = 1 << 24, kOwned = 1 << 25, kMade = 1 << 26,
              kWindow = 1 << 28, kAway = kWindow + 4096,
              kAwayPlace = kAway + 2048, kMeta = kAway + 4096,
              kLost = kAway + 8192, kLostPlace = kLost + 4096,
              kTask = kWindow + 4095;

std::vector<ScriptWrappable*> Singles(LocalDOMWindow* window) {
  Document* document = window->document();
  return {window->location(),
          window->navigator(),
          window->history(),
          window->screen(),
          DOMWindowPerformance::performance(*window),
          window->visualViewport(),
          &document->implementation(),
          window->customElements(ToScriptStateForMainWorld(window->GetFrame())),
          GlobalTrustedTypes::trustedTypes(
              ToScriptStateForMainWorld(window->GetFrame()), *window),
          GlobalCrypto::crypto(*window)};
}

bool Opening();
enum Owned {
  kClassList,
  kStyle,
  kDataset,
  kChildren,
  kChildNodes,
  kAttributes,
  kImplementation,
  kGiven,
  kLidPaper,
  kLidImplementation,
  kOwnedKinds
};
ScriptWrappable* OwnedOf(Node* node, int kind) {
  auto* element = DynamicTo<Element>(node);
  switch (kind) {
    case kClassList:
      return element ? &element->classList() : nullptr;
    case kStyle:
      return element ? element->style() : nullptr;
    case kDataset:
      return element ? &element->dataset() : nullptr;
    case kChildren:
      return node->IsContainerNode() ? To<ContainerNode>(node)->children()
                                     : nullptr;
    case kChildNodes:
      return node->childNodes();
    case kAttributes:
      return element ? element->attributesForBindings() : nullptr;
    case kGiven: {
      TreeScope* scope =
          node->IsDocumentNode() ? static_cast<TreeScope*>(To<Document>(node))
          : node->IsShadowRoot() ? static_cast<TreeScope*>(To<ShadowRoot>(node))
                                 : nullptr;
      return scope && (Opening() || scope->*Get(GivenOf()))
                 ? &scope->EnsureAdoptedStyleSheets()
                 : nullptr;
    }
    case kLidPaper: {
      auto* document = DynamicTo<Document>(node);
      return document && !document->IsTemplateDocument()
                 ? static_cast<Node*>(&document->EnsureTemplateDocument())
                 : nullptr;
    }
    case kLidImplementation: {
      auto* document = DynamicTo<Document>(node);
      return document && !document->IsTemplateDocument()
                 ? &document->EnsureTemplateDocument().implementation()
                 : nullptr;
    }
    case kImplementation: {
      auto* document = DynamicTo<Document>(node);
      return document ? &document->implementation() : nullptr;
    }
  }
  return nullptr;
}
int KindOf(const char* name) {
  const std::string_view n(name);
  return n == "DOMTokenList"                                       ? kClassList
         : n == "CSSStyleDeclaration" || n == "CSSStyleProperties" ? kStyle
         : n == "DOMStringMap"                                     ? kDataset
         : n == "HTMLCollection"                                   ? kChildren
         : n == "NodeList"                                         ? kChildNodes
         : n == "NamedNodeMap"                                     ? kAttributes
         : n == "DOMImplementation"              ? kImplementation
         : n == "V8ObservableArrayCSSStyleSheet" ? kGiven
                                                 : -1;
}

bool IsNode(const WrapperTypeInfo* kind) {
  for (; kind; kind = kind->parent_class)
    if (kind == V8Node::GetWrapperTypeInfo())
      return true;
  return false;
}

struct Keeping {
  std::map<const void*, int> ids;
  Odds strange;
  int fields = 0;
};

thread_local Keeping* g_keeping = nullptr;
extern int g_credentials;
ScriptWrappable* NativeOf(int id);

ScriptState* Ours(LocalFrame* frame) {
  return ToScriptState(frame, *DOMWrapperWorld::EnsureIsolatedWorld(
                                  frame->DomWindow()->GetIsolate(), 900));
}

ScriptWrappable* Behind(v8::Isolate* isolate, v8::Local<v8::Value> value) {
  return !value.IsEmpty() && value->IsObject() &&
                 value.As<v8::Object>()->IsApiWrapper() &&
                 (V8DOMWrapper::IsWrapper(isolate, value.As<v8::Object>()) ||
                  ToWrapperTypeInfo(value.As<v8::Object>()) ==
                      V8Window::GetWrapperTypeInfo())
             ? ToAnyScriptWrappable(isolate, value.As<v8::Object>())
             : nullptr;
}

void RefCall(const v8::FunctionCallbackInfo<v8::Value>& info) {
  int id = -1;
  if (ScriptWrappable* native = Behind(info.GetIsolate(), info[0]);
      native && g_keeping)
    if (auto at = g_keeping->ids.find(native); at != g_keeping->ids.end())
      id = at->second;
  info.GetReturnValue().Set(id);
}
void GetCall(const v8::FunctionCallbackInfo<v8::Value>& info) {
  ScriptState* state = ScriptState::ForCurrentRealm(info.GetIsolate());
  ScriptWrappable* native = NativeOf(info[0].As<v8::Int32>()->Value());
  if (native)
    info.GetReturnValue().Set(native->ToV8(state));
}

ScriptState* Ours(LocalFrame*);
int TakeInt(base::PickleIterator&);
#include "engine/rest_feed.inc"
#include "engine/rest_make.inc"

#include "engine/rest_kinds.inc"

v8::Local<v8::Object> Table(ScriptState* state, int realm) {
  v8::Isolate* isolate = state->GetIsolate();
  v8::Local<v8::Context> context = state->GetContext();
  v8::TryCatch caught(isolate);
  v8::Local<v8::Value> made;
  v8::Local<v8::Script> script;
  v8::Local<v8::Value> with[] = {
      v8::Function::New(context, RefCall).ToLocalChecked(),
      v8::Function::New(context, GetCall).ToLocalChecked(),
      v8::Function::New(context, DoCall).ToLocalChecked(),
      v8::Int32::New(isolate, kMade + (realm << 16))};
  if (!v8::Script::Compile(context,
                           v8::String::NewFromUtf8Literal(isolate, kTable))
           .ToLocal(&script) ||
      !script->Run(context).ToLocal(&made) ||
      !made.As<v8::Function>()
           ->Call(context, context->Global(), 4, with)
           .ToLocal(&made)) {
    return v8::Local<v8::Object>();
  }
  return made.As<v8::Object>();
}

struct Realm {
  LocalDOMWindow* window;
  ScriptState* state;
  std::vector<ScriptWrappable*> singles, made;
  bool gone = false;
};

v8::StartupData KeepField(v8::Local<v8::Object> holder, int index, void* data) {
  ++static_cast<Keeping*>(data)->fields;
  return {nullptr, 0};
}
v8::StartupData KeepData(v8::Local<v8::Context> holder, int index, void* data) {
  return {nullptr, 0};
}
v8::StartupData KeepWrapper(v8::Local<v8::Object> holder,
                            void* cpp,
                            void* data) {
  if (!cpp)
    return {nullptr, 0};
  auto* keeping = static_cast<Keeping*>(data);
  auto at = keeping->ids.find(cpp);
  if (at == keeping->ids.end() &&
      (holder->IsArrayBuffer() || holder->IsArrayBufferView()))
    return {nullptr, 0};
  if (at == keeping->ids.end() && IsMainThread() &&
      !ToWrapperTypeInfo(holder) &&
      v8::IsTask(v8::Isolate::GetCurrent(), holder)) {
    char* id = new char[4];
    const int one = kTask;
    UNSAFE_BUFFERS(memcpy(id, &one, 4));
    return {id, 4};
  }

  if (at == keeping->ids.end()) {
    const WrapperTypeInfo* kind = ToWrapperTypeInfo(holder);
    keeping->strange.Add();
    return {nullptr, 0};
  }
  char* out = new char[4];
  UNSAFE_BUFFERS(memcpy(out, &at->second, 4));
  return {out, 4};
}

struct LateOut;
void KeepLate(const Realm&, const std::vector<Node*>&, LateOut&);
void KeepParts(const std::vector<Node*>&, Keeping&, base::Pickle&);

using GuestSet = GCedHeapHashSet<WeakMember<Node>>;
GuestSet& Guests() {
  static base::NoDestructor<Persistent<GuestSet>> all(
      MakeGarbageCollected<GuestSet>());
  return **all;
}
bool IsGuest(Node* node) {
  auto* element = DynamicTo<Element>(node);
  if (!element || Guests().empty() || !Guests().Contains(node))
    return false;

  auto* parent = element->parentElement();
  const String name = element->localName();
  const bool outside = parent &&
                       (parent->HasTagName(html_names::kBodyTag) ||
                        parent->HasTagName(html_names::kHTMLTag) ||
                        parent->HasTagName(html_names::kHeadTag)) &&
                       (name == "div" || name == "style" || name == "link" ||
                        name == "script" || name == "iframe");
  if (!outside &&
      !(element->GetShadowRoot() && !element->GetShadowRoot()->IsUserAgent()) &&
      !name.contains('-'))
    return false;
  for (Node& one : NodeTraversal::InclusiveDescendantsOf(*element))
    if (!(static_cast<ScriptWrappable*>(&one)->*Get(Wrapper())).IsEmpty()) {
      return false;
    }
  return true;
}

struct Tree {
  std::vector<Node*> nodes;
  base::Pickle out;
  Odds strange;
  void Write(Node* node) {
    nodes.push_back(node);
    const int type = node->getNodeType();
    out.WriteInt(type);
    if (type == Node::kElementNode) {
      auto* element = To<Element>(node);
      Put(out, element->namespaceURI());
      Put(out, element->prefix());
      Put(out, element->localName());
      auto* script =
          IsA<HTMLScriptElement>(*element) || IsA<SVGScriptElement>(*element)
              ? ScriptLoaderFromElement(element)
              : nullptr;
      out.WriteBool(script && script->AlreadyStarted());
      const auto attributes = element->Attributes();
      out.WriteInt(attributes.size());
      for (const auto& one : attributes) {
        Put(out, one.NamespaceURI());
        Put(out, one.Prefix());
        Put(out, one.LocalName());
        Put(out, one.Value());
      }
      Put(out, element->nonce());
      Put(out, element->IsStyledElement() && element->InlineStyle() &&
                       element->InlineStyle()->PropertyCount()
                   ? element->InlineStyle()->AsText()
                   : String());
      auto* input = DynamicTo<HTMLInputElement>(element);
      auto* area = DynamicTo<HTMLTextAreaElement>(element);
      out.WriteInt(input ? 1 : area ? 2 : 0);
      if (input) {
        Put(out, input->Value());
        out.WriteBool(input->Checked());
        out.WriteBool(input->indeterminate());
      }
      if (area)
        Put(out, area->Value());
      if (auto* own = input
                          ? static_cast<HTMLFormControlElementWithState*>(input)
                          : area)
        out.WriteInt(own->UserHasEditedTheField() |
                     own->UserHasEditedTheFieldAndBlurred() << 1 |
                     (input && input->HasBeenPasswordField()) << 2);
      const ScrollOffset at =
          element->GetLayoutBox() &&
                  element->GetLayoutBox()->GetScrollableArea()
              ? element->GetLayoutBox()->GetScrollableArea()->GetScrollOffset()
              : ScrollOffset();
      const double zoom = element->GetLayoutBox() && element->GetComputedStyle()
                              ? element->GetComputedStyle()->EffectiveZoom()
                              : 1;
      out.WriteDouble(at.y() / zoom);
      out.WriteDouble(at.x() / zoom);
      auto* control = ListedElement::From(*element);
      FormControlState form =
          control && control->ClassSupportsStateRestore() &&
                  !(input && input->FormControlType() ==
                                 mojom::blink::FormControlType::kInputPassword)
              ? control->SaveFormControlState()
              : FormControlState();
      out.WriteInt(form.ValueSize());
      for (wtf_size_t n = 0; n < form.ValueSize(); ++n)
        Put(out, form[n]);
      ShadowRoot* shadow = element->GetShadowRoot();
      const bool open = shadow && !shadow->IsUserAgent();
      out.WriteBool(open);
      if (open) {
        out.WriteInt((shadow->GetMode() == ShadowRootMode::kOpen) |
                     shadow->delegatesFocus() << 1 |
                     shadow->IsManualSlotting() << 2 |
                     shadow->serializable() << 3 | shadow->clonable() << 4);
        Write(shadow);
      }
      auto* lid = DynamicTo<HTMLTemplateElement>(element);
      out.WriteBool(lid);
      if (lid)
        Write(lid->content());
    } else if (type == Node::kTextNode || type == Node::kCommentNode ||
               type == Node::kCdataSectionNode) {
      Put(out, To<CharacterData>(node)->data());
      return;
    } else if (type == Node::kDocumentTypeNode) {
      auto* kind = To<DocumentType>(node);
      Put(out, kind->name());
      Put(out, kind->publicId());
      Put(out, kind->systemId());
      return;
    } else if (type == Node::kAttributeNode) {
      auto* attr = To<Attr>(node);
      const int on =
          attr->ownerElement()
              ? static_cast<int>(
                    std::ranges::find(
                        nodes, static_cast<Node*>(attr->ownerElement())) -
                    nodes.begin())
              : -1;
      out.WriteInt(on);
      if (on == static_cast<int>(nodes.size()))
        strange.Add();
      Put(out, attr->namespaceURI());
      Put(out, attr->prefix());
      Put(out, attr->localName());
      Put(out, attr->value());
      return;
    } else if (type == Node::kDocumentNode) {
      auto* document = To<Document>(node);
      out.WriteInt(document->GetCompatibilityMode());
      Put(out, document->Url().GetString());
      Put(out, document->contentType());
    } else if (type != Node::kDocumentFragmentNode) {
      strange.Add();
      return;
    }
    int count = 0;
    for (Node* child = node->firstChild(); child; child = child->nextSibling())
      count += !IsGuest(child);
    out.WriteInt(count);
    for (Node* child = node->firstChild(); child; child = child->nextSibling())
      if (!IsGuest(child))
        Write(child);
  }
};

struct Opened {
  std::string head;
  const char* blob = nullptr;
  int size = 0;
  std::string url;
  std::set<std::string> frames;
  STACK_ALLOCATED_IGNORE("") base::PickleIterator in;
  std::unique_ptr<base::Pickle> pickle;
  int opening = -1;
  bool done = false, finished = false;
  int realms = 0, documents = 0, next = 0, tries = 0;
  Persistent<GCedHeapVector<Member<LocalDOMWindow>>> windows;
  Persistent<GCedHeapVector<Member<Document>>> papers;
  Persistent<GCedHeapVector<Member<LocalDOMWindow>>> lost;
  Persistent<GCedHeapVector<Member<Node>>> nodes;
  std::vector<Persistent<GCedHeapVector<Member<ScriptWrappable>>>> built;
  Persistent<ScriptWrappable> scope;
  Persistent<GCedHeapVector<Member<ScriptWrappable>>> hold;
  std::vector<std::pair<int, std::vector<int64_t>>> makers;
  String formats;
  int formats_at = 0, formats_count = 0, loaded_at = 0, loaded_count = 0;
  std::vector<int> away;
  STACK_ALLOCATED_IGNORE("") base::PickleIterator scopes;
  STACK_ALLOCATED_IGNORE("") base::PickleIterator moves;
  std::vector<Persistent<HTMLMediaElement>> films;
  std::vector<int> contexts, owners;
  std::map<int, Persistent<HTMLIFrameElement>> stand_ins;
  std::vector<v8::Global<v8::Object>> tasks;
  std::vector<std::vector<std::string>> allowed;
  std::vector<std::string> addresses;
  std::vector<bool> firsts;
  std::vector<std::string> written;
  std::vector<v8::Global<v8::Data>> values;
  std::vector<String> texts;
  int left = 0;
  std::map<int, std::pair<int, int>> owned;
  struct Scrolled {
    int id;
    double top, left;
  };
  std::vector<Scrolled> scrolled;
  std::map<int, v8::Global<v8::Object>> waiting;
  std::map<int, std::vector<v8::Global<v8::Object>>> twins;
  base::TimeTicks begun, made_nodes, made_others, dressing;
};
Opened ReadSaved(std::string_view all) {
  Opened o;
  uint64_t head = 0;
  UNSAFE_BUFFERS(memcpy(&head, all.data(), 8));
  o.head = std::string(all.substr(16, head));
  const size_t from = 16 + ((head + 15) & ~size_t{15});
  o.blob = all.substr(from).data();
  o.size = all.size() - from;
  o.pickle = std::make_unique<base::Pickle>(
      base::Pickle::WithData(base::as_byte_span(o.head)));
  o.in = base::PickleIterator(*o.pickle);
  CHECK(o.in.ReadString(&o.url));
  for (int n = TakeInt(o.in); n > 0; --n) {
    std::string one;
    CHECK(o.in.ReadString(&one));
    o.addresses.push_back(one);
    if (!one.starts_with("about:"))
      o.frames.insert(one);
  }
  return o;
}
thread_local Opened* t_saved = nullptr;
Opened& Saved() {
  if (t_saved)
    return *t_saved;
  if (!IsMainThread()) {
    thread_local Opened* const none = new Opened();
    return *none;
  }
  static base::NoDestructor<Opened> page(
      Given().empty() ? Opened() : ReadSaved(Given()[0]));
  return *page;
}

Frame* AwayFrame(int n) {
  auto& page = Saved();
  const int on = page.away.at(n);
  auto* owner =
      on < 0 ? nullptr
             : DynamicTo<HTMLFrameOwnerElement>(page.nodes->at(on).Get());
  return owner ? owner->ContentFrame() : nullptr;
}
bool Opening() {
  return Saved().blob;
}
ScriptWrappable* NativeOf(int id) {
  auto& page = Saved();
  if (id < 0)
    return nullptr;
  if (id >= kLostPlace) {
    auto* window =
        page.lost && id - kLostPlace < static_cast<int>(page.lost->size())
            ? page.lost->at(id - kLostPlace).Get()
            : nullptr;
    return window ? window->location() : nullptr;
  }
  if (id >= kLost)
    return page.lost && id - kLost < static_cast<int>(page.lost->size())
               ? page.lost->at(id - kLost).Get()
               : nullptr;
  if (id >= kMeta)
    return nullptr;
  if (id >= kAwayPlace) {
    Frame* frame = AwayFrame(id - kAwayPlace);
    return frame ? frame->DomWindow()->location() : nullptr;
  }
  if (id >= kAway) {
    Frame* frame = AwayFrame(id - kAway);
    return frame ? frame->DomWindow() : nullptr;
  }
  if (page.scope && id >= kSingle && id < kOwned)
    return nullptr;
  if (id >= kWindow)
    return page.scope ? page.scope.Get() : page.windows->at(id - kWindow);
  if (id >= kMade) {
    const int realm = (id - kMade) >> 16, n = (id - kMade) & 65535;
    return realm < static_cast<int>(page.built.size()) && page.built[realm] &&
                   n < static_cast<int>(page.built[realm]->size())
               ? page.built[realm]->at(n).Get()
               : nullptr;
  }
  if (id >= kOwned) {
    auto [node, kind] = page.owned.at(id);
    return OwnedOf(page.nodes->at(node), kind);
  }
  if (id >= kSingle) {
    LocalDOMWindow* window = page.windows->at((id - kSingle) >> 5);
    Document* document = window->document();
    switch ((id - kSingle) & 31) {
      case 0:
        return window->location();
      case 1:
        return window->navigator();
      case 2:
        return window->history();
      case 3:
        return window->screen();
      case 4:
        return DOMWindowPerformance::performance(*window);
      case 5:
        return window->visualViewport();
      case 6:
        return &document->implementation();
      case 7:
        return window->customElements();
      case 9:
        return GlobalCrypto::crypto(*window);
      case 10:
        return window->external();
      case 11: {
        static base::NoDestructor<Persistent<
            GCedHeapHashMap<Member<LocalDOMWindow>, Member<ScreenOrientation>>>>
            all(MakeGarbageCollected<GCedHeapHashMap<
                    Member<LocalDOMWindow>, Member<ScreenOrientation>>>());
        auto& one = (*all)->insert(window, nullptr).stored_value->value;
        if (!one)
          one = MakeGarbageCollected<ScreenOrientation>(window);
        return static_cast<EventTarget*>(one.Get());
      }
      default:
        return nullptr;
    }
  }
  return page.nodes->at(id);
}
EventTarget* TargetOf(int id) {
  ScriptWrappable* one = NativeOf(id);
  return !one ? nullptr
         : id >= kWindow
             ? static_cast<EventTarget*>(static_cast<DOMWindow*>(one))
         : id < kSingle ? static_cast<EventTarget*>(static_cast<Node*>(one))
                        : static_cast<EventTarget*>(one);
}

void Fasten(v8::Isolate*, ScriptWrappable*, v8::Local<v8::Object>);

void OpenWrapper(v8::Local<v8::Object> holder,
                 v8::StartupData payload,
                 void* data) {
  if (payload.raw_size != 4)
    return;
  int id;
  UNSAFE_BUFFERS(memcpy(&id, payload.data, 4));
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  if (id == kTask) {
    Saved().tasks.emplace_back(isolate, holder);
    return;
  }
  ScriptWrappable* native =
      id >= kAway && id < kAwayPlace ? nullptr : NativeOf(id);
  if (!native) {
    auto& first = Saved().waiting[id];
    if (id >= kMeta && id < kLost && !first.IsEmpty()) {
      Saved().twins[id].emplace_back(isolate, holder);
      return;
    }
    first.Reset(isolate, holder);
    return;
  }
  V8DOMWrapper::SetNativeInfo(isolate, holder, native);
  if (id < kWindow || (id >= kAwayPlace && id < kLost) || id >= kLostPlace)
    Fasten(isolate, native, holder);
}

void Fasten(v8::Isolate* isolate,
            ScriptWrappable* native,
            v8::Local<v8::Object> holder) {
  auto& place = native->*Get(Wrapper());
  if (ToWrapperTypeInfo(native)->SupportsDroppingWrapper())
    place.Reset(isolate, holder,
                TraceWrapperV8Reference<v8::Object>::IsDroppable{});
  else
    place.Reset(isolate, holder);
}

#include "engine/rest_blob.inc"
#include "engine/rest_bits.inc"
#include "engine/rest_place.inc"
#include "engine/rest_late.inc"

bool MayStyle(Document& document, Element* element, const String& text) {
  auto* context = document.GetExecutionContext();
  auto* rules =
      context ? context->GetContentSecurityPolicyForCurrentWorld() : nullptr;
  return !rules ||
         rules->AllowInline(ContentSecurityPolicy::InlineType::kStyleAttribute,
                            element, text, String(), document.Url().GetString(),
                            TextPosition::BelowRangePosition(),
                            ReportingDisposition::kSuppressReporting);
}

Node* ReadNode(Document& document, base::PickleIterator& in, Node* given) {
  auto& nodes = *Saved().nodes;
  const wtf_size_t at = nodes.size();
  nodes.push_back(given);
  const int type = TakeInt(in);
  Node* node = given;
  if (type == Node::kElementNode) {
    String space, prefix, name, value;
    bool started;
    CHECK(Take(in, space) && Take(in, prefix) && Take(in, name) &&
          in.ReadBool(&started));
    Element* element = document.CreateElement(
        QualifiedName(AtomicString(prefix), AtomicString(name),
                      AtomicString(space)),
        (space == html_names::xhtmlNamespaceURI && name == "input"
             ? CreateElementFlags::ByParser(&document)
             : CreateElementFlags())
            .SetAlreadyStarted(started),
        g_null_atom, nullptr);
    node = element;
    nodes[at] = node;
    if (auto* frame = DynamicTo<HTMLFrameElementBase>(element))
      for (size_t n = 1; n < Saved().owners.size(); ++n)
        if (Saved().owners[n] == static_cast<int>(at)) {
          const std::string& its = Saved().addresses[n];
          if (Saved().firsts[n] || its == "about:blank")
            LoadThis()[frame] = "about:blank";
          else if (its.starts_with("http"))
            LoadThis()[frame] = its;
        }
    const int count = TakeInt(in);
    Vector<Attribute, kAttributePrealloc> attributes;
    for (int n = 0; n < count; ++n) {
      CHECK(Take(in, space) && Take(in, prefix) && Take(in, name) &&
            Take(in, value));
      attributes.push_back(
          Attribute(QualifiedName(AtomicString(prefix), AtomicString(name),
                                  AtomicString(space)),
                    AtomicString(value)));
    }
    if (auto* frame = DynamicTo<HTMLFrameElementBase>(element))
      for (const auto& one : attributes)
        if (one.GetName() == html_names::kSrcAttr &&
            ProtocolIsJavaScript(one.Value().GetString().StripWhiteSpace()))
          LoadThis()[frame] = "about:blank";
    String mark, style;
    CHECK(Take(in, mark) && Take(in, style));
    const auto styled =
        std::ranges::find_if(attributes, [](const Attribute& one) {
          return one.GetName() == html_names::kStyleAttr;
        });
    if (!style.IsNull() && styled != attributes.end() &&
        !MayStyle(document, element, styled->Value()))
      attributes.erase(styled);
    if (count || IsA<HTMLInputElement>(element))
      element->ParserSetAttributes(attributes);
    if (!style.IsNull() &&
        !(element->InlineStyle() && element->InlineStyle()->AsText() == style))
      element->style()->setCSSText(document.GetExecutionContext(), style,
                                   IGNORE_EXCEPTION);
    value = mark;
    if (!value.empty())
      element->setNonce(AtomicString(value));
    const int form = TakeInt(in);
    bool checked = false;
    if (form)
      CHECK(Take(in, value));
    bool half = false;
    if (form == 1)
      CHECK(in.ReadBool(&checked) && in.ReadBool(&half));
    const int hand = form ? TakeInt(in) : 0;
    double top, left;
    bool shadow, lid;
    CHECK(in.ReadDouble(&top) && in.ReadDouble(&left));
    if (top || left)
      Saved().scrolled.push_back({static_cast<int>(at), top, left});
    FormControlState state;
    for (int n = TakeInt(in); n > 0; --n) {
      String one;
      CHECK(Take(in, one));
      state.Append(one);
    }
    CHECK(in.ReadBool(&shadow));
    if (shadow) {
      const int how = TakeInt(in);
      ReadNode(document, in,
               &element->AttachShadowRootInternal(
                   how & 1 ? ShadowRootMode::kOpen : ShadowRootMode::kClosed,
                   how & 2 ? FocusDelegation::kDelegateFocus
                           : FocusDelegation::kNone,
                   how & 4 ? SlotAssignmentMode::kManual
                           : SlotAssignmentMode::kNamed,
                   CustomElementRegistryAssignment::Inherit(), how & 8,
                   how & 16, g_null_atom));
    }
    CHECK(in.ReadBool(&lid));
    if (lid)
      ReadNode(document, in, To<HTMLTemplateElement>(element)->content());
    const int children = TakeInt(in);
    for (int n = 0; n < children; ++n)
      element->AppendChild(ReadNode(document, in, nullptr));
    if (IsA<HTMLInputElement>(element))
      element->FinishParsingChildren();
    if (state.ValueSize())
      if (auto* control = ListedElement::From(*element))
        control->RestoreFormControlState(state);
    if (auto* input = DynamicTo<HTMLInputElement>(element)) {
      if (input->Value() != value)
        input->SetValue(value);
      if (input->Checked() != checked)
        input->SetChecked(checked);
      if (half)
        input->setIndeterminate(true);
    }
    if (auto* area = DynamicTo<HTMLTextAreaElement>(element);
        area && area->Value() != value)
      area->SetValue(value);
    if (hand) {
      if (auto* input = DynamicTo<HTMLInputElement>(element); input && hand & 4)
        input->MaybeSetHasBeenPasswordField();
      auto* own = IsA<HTMLInputElement>(element)
                      ? static_cast<HTMLFormControlElementWithState*>(
                            To<HTMLInputElement>(element))
                      : To<HTMLTextAreaElement>(element);
      if (hand & 1)
        own->SetUserHasEditedTheField();
      if (hand & 2)
        own->SetUserHasEditedTheFieldAndBlurred();
    }
    return node;
  }
  if (type == Node::kTextNode || type == Node::kCommentNode ||
      type == Node::kCdataSectionNode) {
    String text;
    CHECK(Take(in, text));
    node = type == Node::kTextNode
               ? static_cast<Node*>(Text::Create(document, text))
           : type == Node::kCommentNode
               ? static_cast<Node*>(Comment::Create(document, text))
               : CDATASection::Create(document, text);
    nodes[at] = node;
    return node;
  }
  if (type == Node::kDocumentTypeNode) {
    String name, open, system;
    CHECK(Take(in, name) && Take(in, open) && Take(in, system));
    node = MakeGarbageCollected<DocumentType>(&document, name, open, system);
    nodes[at] = node;
    return node;
  }
  if (type == Node::kAttributeNode) {
    const int on = TakeInt(in);
    String space, prefix, name, value;
    CHECK(Take(in, space) && Take(in, prefix) && Take(in, name) &&
          Take(in, value));
    if (on >= 0) {
      node = To<Element>(nodes[on].Get())
                 ->getAttributeNodeNS(AtomicString(space), AtomicString(name));
      nodes[at] = node;
      return node;
    }
    node = MakeGarbageCollected<Attr>(
        document,
        QualifiedName(AtomicString(prefix), AtomicString(name),
                      AtomicString(space)),
        AtomicString(value));
    nodes[at] = node;
    return node;
  }
  if (type == Node::kDocumentNode) {
    document.SetCompatibilityMode(
        static_cast<Document::CompatibilityMode>(TakeInt(in)));
    String url;
    CHECK(Take(in, url));
    if (document.Url().GetString() != url)
      document.SetURL(KURL(url));
    String kind;
    CHECK(Take(in, kind));
    if (document.contentType() != kind)
      document.SetMimeType(AtomicString(kind));
  }
  if (!node) {
    node = DocumentFragment::Create(document);
    nodes[at] = node;
  }
  const int children = TakeInt(in);
  for (int n = 0; n < children; ++n)
    To<ContainerNode>(node)->AppendChild(ReadNode(document, in, nullptr));
  return node;
}

std::vector<Node*> NodesOf(ScriptWrappable* native,
                           const WrapperTypeInfo* kind) {
  const std::string_view name(kind->interface_name);
  if (name == "CSSStyleDeclaration" || name == "CSSStyleProperties") {
    static const void* const inside =
        *reinterpret_cast<const void* const*>(static_cast<ScriptWrappable*>(
            MakeGarbageCollected<InlineCSSStyleDeclaration>(nullptr)));
    if (*reinterpret_cast<const void* const*>(native) == inside)
      return {(static_cast<InlineCSSStyleDeclaration*>(
                   static_cast<CSSStyleDeclaration*>(native))
                   ->*Get(InlineOf()))
                  .Get()};
    static const void* const computed =
        *reinterpret_cast<const void* const*>(static_cast<ScriptWrappable*>(
            MakeGarbageCollected<CSSComputedStyleDeclaration>(
                static_cast<Element*>(nullptr))));
    if (*reinterpret_cast<const void* const*>(native) == computed)
      return {(static_cast<CSSComputedStyleDeclaration*>(
                   static_cast<CSSStyleDeclaration*>(native))
                   ->*Get(CssOf()))
                  .Get()};
  }
  if (name == "CanvasRenderingContext2D") {
    return {static_cast<CanvasRenderingContext2D*>(native)->canvas()};
  }
  if (name == "DOMTokenList")
    return {(static_cast<DOMTokenList*>(native)->*Get(TokensOf())).Get()};
  if (name == "NamedNodeMap")
    return {(static_cast<NamedNodeMap*>(native)->*Get(MapOf())).Get()};
  if (name == "HTMLCollection" || name == "HTMLFormControlsCollection" ||
      name == "HTMLOptionsCollection")
    return {&static_cast<HTMLCollection*>(native)->ownerNode()};
  if (name == "StylePropertyMapReadOnly")
    return {
        static_cast<Node*>((static_cast<ComputedStylePropertyMap*>(
                                static_cast<StylePropertyMapReadOnly*>(native))
                                ->*Get(StyleMapOf()))
                               .Get())};
  if (name == "TextTrack") {
    auto* one = static_cast<TextTrack*>(static_cast<EventTarget*>(native));
    if (one->TrackType() == TextTrack::kTrackElement)
      return {static_cast<Node*>(
          static_cast<LoadableTextTrack*>(one)->TrackElement())};
    return {};
  }
  if (name == "NodeList" || name == "RadioNodeList") {
    std::vector<Node*> all;
    auto* one = static_cast<NodeList*>(native);
    if (one->IsChildNodeList() || one->IsEmptyNodeList())
      all.push_back(one->VirtualOwnerNode());
    else {
      if (auto* live = LiveList(one))
        all.push_back(&live->ownerNode());
      else
        for (unsigned n = 0; n < one->length(); ++n)
          all.push_back(one->item(n));
    }
    return all;
  }
  if (name == "SVGAnimatedString")
    return {static_cast<SVGAnimatedString*>(native)->ContextElement()};
  if (name == "SVGAnimatedLength")
    return {static_cast<SVGAnimatedLength*>(native)->ContextElement()};
  if (name == "ResizeObserverEntry")
    return {static_cast<ResizeObserverEntry*>(native)->target()};
  if (name == "IntersectionObserverEntry")
    return {static_cast<IntersectionObserverEntry*>(native)->target()};
  if (name == "MutationRecord") {
    auto* one = static_cast<MutationRecord*>(native);
    std::vector<Node*> all{one->target(), one->previousSibling(),
                           one->nextSibling()};
    if (one->type() == "childList")
      for (auto* list : {one->addedNodes(), one->removedNodes()})
        for (unsigned n = 0; n < list->length(); ++n)
          all.push_back(list->item(n));
    return all;
  }
  if (name == "ValidityState")
    return {static_cast<Node*>(
        &(static_cast<ValidityState*>(native)->*Get(ValidOf()))
             ->ToHTMLElement())};
  if (name == "TextTrackList")
    return {static_cast<Node*>(
        static_cast<TextTrackList*>(static_cast<EventTarget*>(native))
            ->Owner())};
  if (name == "Range")
    return {static_cast<Range*>(native)->startContainer(),
            static_cast<Range*>(native)->endContainer()};
  if (IsKind(native, V8Event::GetWrapperTypeInfo()))
    if (EventTarget* target = static_cast<Event*>(native)->target())
      return {target->ToNode()};
  return {};
}

std::map<const void*, String>& Read() {
  static base::NoDestructor<std::map<const void*, String>> all;
  return *all;
}

struct Asked {
  const ScriptPromiseResolverBase* by;
  std::string name;
  v8::Local<v8::Data> promise;
};
int g_credentials = 0;

int Ending(const std::string& name) {
  return name == "Window.fetch" || name == "Response.text" ||
                 name == "Response.json" || name == "Response.blob" ||
                 name == "Response.arrayBuffer" || name == "Response.bytes" ||
                 name == "Response.formData"
             ? 1
         : name == "CredentialsContainer.get" ||
                 name == "PresentationRequest.reconnect" ||
                 name == "PushManager.subscribe"
             ? 0
         : name == "Notification.requestPermission" ? 2
                                                    : -1;
}

std::vector<Asked> Awaited(v8::Isolate* isolate, ScriptState* state) {
  auto* sample =
      MakeGarbageCollected<ScriptPromiseResolver<IDLUndefined>>(state);
  ScriptPromiseResolverBase* base = sample;
  const size_t offset =
      reinterpret_cast<const char*>(&(base->*Get(SolverOf()))) -
      reinterpret_cast<const char*>(base);
  std::vector<v8::Local<v8::Data>> waiting;
  for (auto one : v8::HeldBesides(isolate, {}))
    if (one->IsValue() && one.As<v8::Value>()->IsPromise() &&
        one.As<v8::Promise>()->State() == v8::Promise::kPending)
      waiting.push_back(one);
  std::vector<std::pair<const void*, size_t>> solvers;
  v8::HoldingAt(isolate, waiting, offset, &solvers);
  std::vector<Asked> all;
  for (auto [at, which] : solvers) {
    auto* one = const_cast<ScriptPromiseResolverBase*>(
        static_cast<const ScriptPromiseResolverBase*>(at));
    const auto& by = one->*Get(SolverName());
    all.push_back(
        {one,
         one == base
             ? ""
             : std::string(by.GetClassName() ? by.GetClassName() : "?") + "." +
                   (by.GetPropertyName() ? by.GetPropertyName() : "?"),
         waiting[which]});
  }
  return all;
}

struct WorkerKept {
  std::string bytes;
  Odds strange;
  base::WaitableEvent done;
};
void KeepInside(WorkerThread*, WorkerKept*);

base::TimeTicks g_awake;
void LetGo() {
  auto& page = Saved();
  if (!page.done)
    return;
  for (auto* all : {&page.windows, &page.lost})
    all->Clear();
  page.papers.Clear();
  page.nodes.Clear();
  page.built.clear();
  page.hold.Clear();
  page.stand_ins.clear();
  page.tasks.clear();
  page.values.clear();
  page.waiting.clear();
  page.twins.clear();
}

std::vector<base::OnceClosure>& Later() {
  static thread_local base::NoDestructor<std::vector<base::OnceClosure>> all;
  return *all;
}
void Awake() {
  auto all = std::exchange(Later(), {});
  for (auto& one : all)
    std::move(one).Run();
}
}
bool StillWaking() {
  return RestsOn() && (IsMainThread() || t_saved) &&
         ((Saved().blob && !Saved().finished) || !Later().empty());
}
void WhenAwake(base::OnceClosure then) {
  Later().push_back(std::move(then));
}
namespace {
std::atomic<int> g_way{0};
}
void OnTheWay(int more) {
  g_way += more;
}
namespace {
struct Letter final : GarbageCollected<Letter> {
  Member<LocalDOMWindow> window;
  Member<MessageEvent> event;
  scoped_refptr<const SecurityOrigin> to;
  void Trace(Visitor* visitor) const {
    visitor->Trace(window);
    visitor->Trace(event);
  }
};
GCedHeapVector<Member<Letter>>& Letters() {
  static base::NoDestructor<Persistent<GCedHeapVector<Member<Letter>>>> all(
      MakeGarbageCollected<GCedHeapVector<Member<Letter>>>());
  return **all;
}

bool IsPlain(const Letter* one) {
  const SerializedScriptValue* data = one->event->DataAsSerializedScriptValue();
  const auto from = one->event->GetSecurityOrigin();
  auto* source = DynamicTo<LocalDOMWindow>(
      one->event->source() ? one->event->source()->ToDOMWindow() : nullptr);
  auto* all = const_cast<SerializedScriptValue*>(data);
  return data && from && !from->IsOpaque() &&
         (!one->to || !one->to->IsOpaque()) && source && source->GetFrame() &&
         (one->event.Get()->*Get(LetterEnds())).empty() &&
         all->BlobDataHandles().empty() &&
         all->GetArrayBufferContentsArray().empty() &&
         all->GetStreams().empty() && all->SharedArrayBuffersContents().empty();
}
}
void KeepLetter(LocalDOMWindow* window,
                MessageEvent* event,
                const SecurityOrigin* to) {
  auto* one = MakeGarbageCollected<Letter>();
  one->window = window;
  one->event = event;
  one->to = to;
  Letters().push_back(one);
}
void LetterArrived(MessageEvent* event) {
  auto& all = Letters();
  for (wtf_size_t n = 0; n < all.size(); ++n)
    if (all[n]->event == event) {
      all.EraseAt(n);
      return;
    }
}
namespace {

GCedHeapVector<Member<MessagePort>>& Ports() {
  static base::NoDestructor<Persistent<GCedHeapVector<Member<MessagePort>>>>
      all(MakeGarbageCollected<GCedHeapVector<Member<MessagePort>>>());
  return **all;
}

struct Halt : base::RefCountedThreadSafe<Halt> {
  explicit Halt(WorkerThread* its) : thread(its) {}
  raw_ptr<WorkerThread, DisableDanglingPtrDetection> thread;
  WorkerKept* kept = nullptr;
  base::WaitableEvent stands, goes;

 private:
  friend class base::RefCountedThreadSafe<Halt>;
  ~Halt() = default;
};
void Stand(WorkerThread* thread, scoped_refptr<Halt> halt) {
  halt->stands.Signal();
  halt->goes.Wait();
  if (halt->kept)
    KeepInside(thread, halt->kept);
}
std::vector<scoped_refptr<Halt>>& Halts() {
  static base::NoDestructor<std::vector<scoped_refptr<Halt>>> all;
  return *all;
}
base::TimeTicks g_held;
void LetWorkersGo() {
  for (auto& one : Halts())
    one->goes.Signal();
  Halts().clear();
}
GCedHeapVector<Member<DedicatedWorker>>& Workers() {
  static base::NoDestructor<Persistent<GCedHeapVector<Member<DedicatedWorker>>>>
      all(MakeGarbageCollected<GCedHeapVector<Member<DedicatedWorker>>>());
  return **all;
}
WorkerThread* ThreadFor(DedicatedWorker* one) {
  auto* proxy = (one->*Get(ProxyOf())).Get();
  return proxy ? (static_cast<ThreadedMessagingProxyBase*>(proxy)
                      ->*Get(ThreadOf()))()
               : nullptr;
}
bool HoldWorkers() {
  g_held = base::TimeTicks::Now();
  for (DedicatedWorker* one : Workers()) {
    WorkerThread* thread = ThreadFor(one);
    if (!thread)
      return false;
    auto halt = base::MakeRefCounted<Halt>(thread);
    Halts().push_back(halt);
    PostCrossThreadTask(
        *thread->GetTaskRunner(TaskType::kInternalDefault), FROM_HERE,
        CrossThreadBindOnce(&Stand, CrossThreadUnretained(thread), halt));
  }
  for (auto& one : Halts())
    if (!one->stands.TimedWait(base::Milliseconds(600)))
      return false;
  return true;
}
base::TimeTicks g_asked;
constexpr base::TimeDelta kPatient = base::Milliseconds(1800);
bool Expects() {
  if (g_way > 0 && !WorkerThread::WorkerThreadCount())
    g_way = 0;
  if (g_way > 0)
    return true;
  auto& letters = Letters();
  for (wtf_size_t n = 0; n < letters.size();)
    if (!letters[n]->window->GetFrame())
      letters.EraseAt(n);
    else if (!IsPlain(letters[n++]))
      return true;
  for (MessagePort* port : Ports())
    if (const auto& pipe = port->*Get(PortPipe());
        pipe && pipe->is_valid() &&
        pipe->handle().QuerySignalsState().readable())
      return true;
  return false;
}

}
void KeepPage(LocalDOMWindow*);
namespace {
void KeepNow(LocalDOMWindow* window) {
  LocalFrame* frame = window->GetFrame();
  if (!frame)
    return Finish({});
  if (!Halts().empty() && Halts().size() != Workers().size())
    LetWorkersGo();
  if (Halts().empty() && !Workers().empty() && !Expects() && !HoldWorkers()) {
    return Finish({});
  }
  if (Expects()) {
    if (base::TimeTicks::Now() - g_held > base::Milliseconds(60))
      LetWorkersGo();
    if (base::TimeTicks::Now() - g_asked > kPatient) {
      return Finish({});
    }
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(FROM_HERE,
                          BindOnce(&KeepPage, WrapPersistent(window)),
                          base::Milliseconds(10));
    return;
  }
  v8::Isolate* isolate = window->GetIsolate();
  auto* mine = V8PerIsolateData::From(isolate);
  const base::TimeTicks begun = base::TimeTicks::Now();
  LetGo();
  v8::Sweep(isolate);
  const base::TimeTicks swept = base::TimeTicks::Now();
  Keeping keeping;
  base::Pickle out;
  v8::StartupData blob;
  base::TimeTicks listed;

  std::vector<std::string> parts_out;

  {
    v8::HandleScope scope(isolate);
    std::vector<Realm> realms;
    std::set<const void*> shown_windows;
    std::vector<DOMWindow*> gone_windows;
    int lost = 0;
    std::vector<Frame*> away;
    for (Frame* one = frame->GetPage()->MainFrame(); one;
         one = one->Tree().TraverseNext())
      if (auto* local = DynamicTo<LocalFrame>(one))
        realms.push_back(
            {local->DomWindow(),
             ToScriptStateForMainWorld(local),
             {},
             {},
             !local->IsMainFrame() &&
                 !DynamicTo<HTMLFrameOwnerElement>(local->Owner())});
      else
        away.push_back(one);
    std::vector<v8::Local<v8::Object>> alive;
    std::vector<std::pair<std::string, v8::Local<v8::Object>>> formats;
    v8::Alive(isolate, &alive, &keeping.strange.count, &formats);

    const base::TimeTicks page_began =
        window->document()->GetStartTime().start_time();
    auto before = [&](LocalDOMWindow* one) {
      return one && one != window && !one->GetFrame() && one->document() &&
             one->document()->GetStartTime().start_time() < page_began;
    };
    auto of_before = [&](v8::Local<v8::Object> one) {
      if (one->IsApiWrapper() &&
          ToWrapperTypeInfo(one) == V8Window::GetWrapperTypeInfo())
        if (ScriptWrappable* native = ToAnyScriptWrappable(isolate, one))
          if (auto* its =
                  DynamicTo<LocalDOMWindow>(static_cast<DOMWindow*>(native)))
            return before(its);
      v8::Local<v8::Context> its;
      ScriptState* state = one->GetCreationContext(isolate).ToLocal(&its)
                               ? ScriptState::MaybeFrom(isolate, its)
                               : nullptr;
      return state &&
             before(DynamicTo<LocalDOMWindow>(
                 (static_cast<ScriptStateImpl*>(state)->*Get(StateFor()))
                     .Get()));
    };
    std::erase_if(alive, of_before);
    std::erase_if(formats, [&](auto& one) { return of_before(one.second); });

    const auto held = v8::HeldBesides(isolate, {});
    for (auto one : alive) {
      v8::Local<v8::Context> its;
      if (!one->GetCreationContext(isolate).ToLocal(&its) ||
          std::ranges::any_of(realms, [&](auto& realm) {
            return realm.state && realm.state->GetContext() == its;
          }))
        continue;
      ScriptState* state = ScriptState::MaybeFrom(isolate, its);
      if (!state || !state->World().IsMainWorld())
        continue;
      auto* old = DynamicTo<LocalDOMWindow>(
          (static_cast<ScriptStateImpl*>(state)->*Get(StateFor())).Get());
      if (!old || old->GetFrame() || !old->document() || before(old))
        continue;

      realms.push_back({old, state, {}, {}, true});
    }
    for (auto one : alive)
      if (ToWrapperTypeInfo(one) == V8Window::GetWrapperTypeInfo())
        if (ScriptWrappable* native = ToAnyScriptWrappable(isolate, one)) {
          auto* old =
              DynamicTo<LocalDOMWindow>(static_cast<DOMWindow*>(native));
          if (old && !old->GetFrame() && old->document() &&
              std::ranges::find(realms, old, &Realm::window) == realms.end())
            realms.push_back({old, nullptr, {}, {}, true});
        }
    v8::Local<v8::Context> context = realms[0].state->GetContext();
    v8::Context::Scope entered(context);
    std::vector<v8::Local<v8::Data>> kept, values;
    out.WriteString(window->Url().GetString().Utf8());
    out.WriteInt(realms.size());

    auto written = [](LocalDOMWindow* one) {
      auto* loader = one->document()->Loader();
      return !one->GetFrame()->IsMainFrame() && loader &&
             !loader->GetResponse()
                  .CurrentRequestUrl()
                  .ProtocolIsInHttpFamily() &&
             one->Url().ProtocolIsInHttpFamily();
    };
    for (auto& realm : realms)
      out.WriteString(realm.gone || written(realm.window)
                          ? "about:blank"
                          : realm.window->Url().GetString().Utf8());

    KeepDirect(isolate, out);
    out.WriteInt((mine->*Get(MainPlans())).size());
    for (const auto& one : (mine->*Get(MainPlans()))) {
      out.WriteInt64(Away(one.key));
      kept.push_back(one.value.Get(isolate));
      out.WriteBool(kept.back()->IsFunctionTemplate());
    }
    auto& names = (*(mine->*Get(Names()))).*Get(NameMap());
    out.WriteInt(names.size());
    for (const auto& one : names) {
      out.WriteInt64(Away(one.key));
      kept.push_back(one.value.Get(isolate));
    }

    std::vector<v8::Local<v8::Data>> plates;
    out.WriteInt(realms.size());
    for (auto& realm : realms) {
      if (!realm.state) {
        out.WriteInt(-1);
        out.WriteInt(0);
        continue;
      }
      out.WriteInt(values.size());
      values.push_back(realm.state->GetContext());
      if (realm.gone) {
        out.WriteInt(0);
        continue;
      }
      auto& makers = realm.state->PerContextData()->*Get(Constructors());
      out.WriteInt(makers.size());
      for (const auto& one : makers) {
        out.WriteInt64(Away(one.key));
        values.push_back(one.value.Get(isolate));
      }
      for (const auto& one : realm.state->PerContextData()->*Get(Plates()))
        plates.push_back(one.value.Get(isolate));
    }
    auto realm_of = [&](v8::Local<v8::Context> world) {
      for (size_t n = 0; n < realms.size(); ++n)
        if (realms[n].state && realms[n].state->GetContext() == world)
          return static_cast<int>(n);
      return -1;
    };

    std::vector<Document*> papers;
    std::vector<Node*> roots, wrapped;
    std::vector<HTMLCanvasElement*> canvases;
    std::vector<std::pair<ScriptWrappable*, int>> others;
    std::vector<v8::Local<v8::Data>> wrappers;
    auto paper_of = [&](Document* one) {
      while (one->IsTemplateDocument())
        one = one->TemplateDocumentHost();
      return one;
    };
    for (auto& realm : realms)
      papers.push_back(realm.window->document());
    std::map<const void*, bool> seen;
    auto place = [&](Node* node) {
      if (Document* paper = paper_of(&node->GetDocument());
          std::ranges::find(papers, paper) == papers.end()) {
        if (paper->domWindow())
          keeping.strange.Soon();
        papers.push_back(paper);
      }
      if (node->isConnected())
        return;
      for (int n = 0; n < 100; ++n) {
        auto* lid = DynamicTo<DocumentFragment>(node->TreeRoot());
        if (!lid || !lid->IsTemplateContent() ||
            !static_cast<TemplateContentDocumentFragment*>(lid)->Host())
          break;
        node = static_cast<TemplateContentDocumentFragment*>(lid)->Host();
        if (node->isConnected())
          return;
      }
      if (auto* attr = DynamicTo<Attr>(node); attr && attr->ownerElement())
        node = attr->ownerElement();
      Node* root = &node->TreeRoot();
      while (auto* shadow = DynamicTo<ShadowRoot>(root))
        root = &shadow->host().TreeRoot();
      if (!root->IsDocumentNode() &&
          std::ranges::find(roots, root) == roots.end())
        roots.push_back(root);
    };
    for (auto one : alive) {
      if (v8::Local<v8::Context> its;
          one->GetCreationContext(isolate).ToLocal(&its))
        if (ScriptState* world = ScriptState::MaybeFrom(isolate, its);
            world && !world->World().IsMainWorld())
          continue;
      const WrapperTypeInfo* its_kind = ToWrapperTypeInfo(one);

      if (!V8DOMWrapper::IsWrapper(isolate, one) &&
          its_kind != V8Window::GetWrapperTypeInfo())
        continue;
      if (one->IsArrayBuffer() || one->IsArrayBufferView())
        continue;
      ScriptWrappable* native = ToAnyScriptWrappable(isolate, one);
      if (!native ||
          std::string_view(its_kind->interface_name) == "ScriptFunctionHolder")
        continue;
      wrappers.push_back(one);
      if (its_kind != V8Window::GetWrapperTypeInfo())
        if (v8::Local<v8::Context> its;
            one->GetCreationContext(isolate).ToLocal(&its) &&
            realm_of(its) >= 0)
          values.push_back(one);
      const WrapperTypeInfo* kind = ToWrapperTypeInfo(native);
      v8::Local<v8::Context> world;
      const int realm = one->GetCreationContext(isolate).ToLocal(&world)
                            ? realm_of(world)
                            : 0;
      if (IsNode(kind)) {
        auto* node = static_cast<Node*>(native);
        wrapped.push_back(node);
        if (seen[native])
          continue;
        seen[native] = true;
        if (auto* paper = DynamicTo<Document>(node);
            paper && paper->IsTemplateDocument()) {
          place(paper->TemplateDocumentHost());
          continue;
        }
        place(node);
      } else if (kind == V8Window::GetWrapperTypeInfo()) {
        shown_windows.insert(native);
        if (std::ranges::none_of(
                realms,
                [&](auto& its) {
                  return static_cast<ScriptWrappable*>(
                             static_cast<DOMWindow*>(its.window)) == native;
                }) &&
            std::ranges::none_of(away, [&](Frame* its) {
              return static_cast<ScriptWrappable*>(its->DomWindow()) == native;
            })) {
          if (static_cast<DOMWindow*>(native)->GetFrame())
            keeping.strange.Soon();
          else if (!keeping.ids.contains(native)) {
            gone_windows.push_back(static_cast<DOMWindow*>(native));
            keeping.ids[native] = kLost + lost;
            ++lost;
          }
        }
      } else if (realm < 0) {
        keeping.strange.Soon();
      } else if (!seen[native]) {
        seen[native] = true;
        others.emplace_back(native, realm);
        for (Node* node : NodesOf(native, kind)) {
          if (!node || seen[static_cast<ScriptWrappable*>(node)])
            continue;
          seen[static_cast<ScriptWrappable*>(node)] = true;
          place(node);
        }
      }
    }

    auto hears = [](ScriptWrappable* one) {
      for (const WrapperTypeInfo* kind = ToWrapperTypeInfo(one); kind;
           kind = kind->parent_class)
        if (kind == V8EventTarget::GetWrapperTypeInfo())
          return true;
      return false;
    };

    for (size_t r = 0; r < realms.size(); ++r) {
      if (realms[r].gone)
        continue;
      Performance* performance =
          DOMWindowPerformance::performance(*realms[r].window);
      auto timed = [&](PerformanceEntry* one) {
        if (one && !seen[static_cast<ScriptWrappable*>(one)]) {
          seen[static_cast<ScriptWrappable*>(one)] = true;
          others.emplace_back(one, r);
        }
      };
      for (auto* all : Timed(performance))
        for (auto& one : *all)
          timed(one);
      if (performance->*Get(TimedOwn())) {
        for (auto& one : (performance->*Get(TimedOwn()))->GetMarks())
          timed(one);
        for (auto& one : (performance->*Get(TimedOwn()))->GetMeasures())
          timed(one);
      } else
        performance->*Get(TimedOwn()) =
            MakeGarbageCollected<UserTiming>(*performance);
      timed((performance->*Get(TimedPaint())).Get());
      timed((performance->*Get(TimedWords())).Get());
    }
    if (v8::Cleaning(isolate))
      keeping.strange.Soon();
    std::vector<const void*> stores, every;

    v8::Alike(isolate, MakeGarbageCollected<EventTargetData>(), &stores);
    v8::HavingAt(
        isolate, stores,
        reinterpret_cast<const char*>(&(window->*Get(EarsOf()))) -
            static_cast<const char*>(v8::Whole(static_cast<ScriptWrappable*>(
                static_cast<DOMWindow*>(window)))),
        &every);
    for (const void* at : every) {
      auto* native =
          const_cast<ScriptWrappable*>(static_cast<const ScriptWrappable*>(at));
      if (seen.contains(native) || !hears(native) ||
          ToWrapperTypeInfo(native) == V8Window::GetWrapperTypeInfo())
        continue;
      auto* target = static_cast<EventTarget*>(native);
      EventTargetData* data = target->GetEventTargetData();
      if (!data)
        continue;
      bool page = false;
      for (const AtomicString& type : data->event_listener_map.EventTypes())
        for (const auto& ear : *data->event_listener_map.Find(type))
          if (auto* call = DynamicTo<JSBasedEventListener>(ear->Callback());
              call && (call->IsJSEventListener() ||
                       !static_cast<JSEventHandler*>(call)
                            ->IsEventHandlerForContentAttribute()))
            page = true;
      auto* its = DynamicTo<LocalDOMWindow>(target->GetExecutionContext());
      const int realm =
          std::ranges::find(realms, its, &Realm::window) - realms.begin();
      if (!page || !its || realm == static_cast<int>(realms.size()))
        continue;
      if (IsNode(ToWrapperTypeInfo(native))) {
        if (auto* node = static_cast<Node*>(native); !node->isConnected()) {
          seen[native] = true;
          place(node);
        }
        continue;
      }
      seen[native] = true;
      others.emplace_back(native, realm);
    }

    for (Node* node : wrapped)
      if (auto* canvas = DynamicTo<HTMLCanvasElement>(node))
        canvases.push_back(canvas);
    for (Document* paper : papers)
      for (HTMLCanvasElement& canvas :
           Traversal<HTMLCanvasElement>::DescendantsOf(*paper))
        canvases.push_back(&canvas);
    for (auto* canvas : canvases)
      if (auto* context = canvas->RenderingContext()
                              ? const_cast<ScriptWrappable*>(
                                    static_cast<const ScriptWrappable*>(
                                        v8::Whole(canvas->RenderingContext())))
                              : nullptr;
          context && !seen[context]) {
        seen[context] = true;
        others.emplace_back(
            context,
            std::max(0, static_cast<int>(
                            std::ranges::find(papers, &canvas->GetDocument()) -
                            papers.begin()) %
                            static_cast<int>(realms.size())));
      }
    std::erase_if(roots, [&](Node* root) {
      return root->IsDocumentFragment() &&
             To<DocumentFragment>(root)->IsTemplateContent();
    });

    Tree tree;
    tree.out.WriteInt(papers.size());
    for (Document* one : papers) {
      tree.out.WriteBool(IsA<HTMLDocument>(one));
      tree.Write(one);
    }
    for (Node* one : wrapped)
      if (auto* attr = DynamicTo<Attr>(one); attr && attr->ownerElement())
        roots.push_back(attr);
    tree.out.WriteInt(roots.size());
    for (Node* one : roots) {
      tree.out.WriteInt(
          std::ranges::find(papers, paper_of(&one->GetDocument())) -
          papers.begin());
      tree.Write(one);
    }
    keeping.strange.Take(tree.strange);
    for (size_t n = 0; n < tree.nodes.size(); ++n)
      if (!keeping.ids
               .emplace(static_cast<ScriptWrappable*>(tree.nodes[n]),
                        static_cast<int>(n))
               .second)
        keeping.strange.Add();
    for (auto& realm : realms)
      if (!realm.gone && HasLocks(realm.window->navigator()))
        keeping.strange.Add();

    std::vector<std::pair<int, int>> owned;
    for (size_t n = 0; n < papers.size(); ++n) {
      Document* lids = (papers[n]->*Get(LidsOf())).Get();
      if (!lids || papers[n]->IsTemplateDocument())
        continue;
      const int at = keeping.ids[static_cast<ScriptWrappable*>(papers[n])];
      if (seen.contains(static_cast<ScriptWrappable*>(lids))) {
        keeping.ids[static_cast<ScriptWrappable*>(lids)] =
            kOwned + owned.size();
        owned.emplace_back(at, kLidPaper);
      }
      keeping.ids[&lids->implementation()] = kOwned + owned.size();
      owned.emplace_back(at, kLidImplementation);
    }
    for (Node* one : wrapped)
      if (!keeping.ids.contains(static_cast<ScriptWrappable*>(one)))
        keeping.strange.Add();
    for (auto& realm : realms) {
      if (realm.gone) {
        out.WriteInt(-2);
        out.WriteBool(false);
        out.WriteString("");
        continue;
      }
      Element* on =
          DynamicTo<HTMLFrameOwnerElement>(realm.window->GetFrame()->Owner());
      out.WriteInt(
          on ? keeping
                   .ids[static_cast<ScriptWrappable*>(static_cast<Node*>(on))]
             : -1);
      out.WriteBool(realm.window->document()->IsInitialEmptyDocument());
      out.WriteString(
          written(realm.window) ? realm.window->Url().GetString().Utf8() : "");
    }
    for (auto& realm : realms) {
      if (realm.gone) {
        out.WriteInt(0);
        continue;
      }
      const auto& rules =
          realm.window->GetContentSecurityPolicy()->GetParsedPolicies();
      out.WriteInt(rules.size());
      for (const auto& one : rules) {
        auto copy = one.Clone();
        auto bytes =
            network::mojom::blink::ContentSecurityPolicy::Serialize(&copy);
        out.WriteData(base::span<const uint8_t>(bytes));
      }
    }
    out.WriteInt(away.size());
    for (size_t n = 0; n < away.size(); ++n) {
      Element* on = DynamicTo<HTMLFrameOwnerElement>(away[n]->Owner());
      auto at = on ? keeping.ids.find(
                         static_cast<ScriptWrappable*>(static_cast<Node*>(on)))
                   : keeping.ids.end();
      out.WriteInt(at == keeping.ids.end() ? -1 : at->second);
      if (at == keeping.ids.end()) {
        gone_windows.push_back(away[n]->DomWindow());
        keeping.ids[static_cast<ScriptWrappable*>(away[n]->DomWindow())] =
            kLost + lost++;
        continue;
      }
      keeping.ids[static_cast<ScriptWrappable*>(away[n]->DomWindow())] =
          kAway + n;
      keeping.ids[away[n]->DomWindow()->location()] = kAwayPlace + n;
    }
    for (size_t n = 0; n < gone_windows.size(); ++n)
      keeping.ids[gone_windows[n]->location()] = kLostPlace + n;
    KeepFilms(tree.nodes, papers, out);
    KeepAddresses(tree.nodes, papers, keeping, out);
    out.WriteBytes(tree.out.payload_bytes());
    for (size_t r = 0; r < realms.size(); ++r) {
      keeping.ids[static_cast<ScriptWrappable*>(
          static_cast<DOMWindow*>(realms[r].window))] = kWindow + r;
      if (realms[r].gone) {
        auto* its = realms[r].window;
        auto rules = std::ranges::find_if(others, [&](const auto& one) {
          return static_cast<size_t>(one.second) == r &&
                 std::string_view(
                     ToWrapperTypeInfo(one.first)->interface_name) ==
                     "TrustedTypePolicyFactory";
        });
        realms[r].singles = {its->location(),
                             its->navigator(),
                             its->history(),
                             its->screen(),
                             DOMWindowPerformance::performance(*its),
                             nullptr,
                             &its->document()->implementation(),
                             nullptr,
                             rules == others.end() ? nullptr : rules->first,
                             GlobalCrypto::crypto(*its),
                             its->external(),
                             nullptr};
        auto turns = std::ranges::find_if(others, [&](const auto& one) {
          return static_cast<size_t>(one.second) == r &&
                 std::string_view(
                     ToWrapperTypeInfo(one.first)->interface_name) ==
                     "ScreenOrientation";
        });
        if (turns != others.end())
          realms[r].singles.back() = turns->first;
      } else
        realms[r].singles = Singles(realms[r].window);
      for (size_t n = 0; n < realms[r].singles.size(); ++n)
        if (realms[r].singles[n])
          keeping.ids[realms[r].singles[n]] = kSingle + (r << 5) + n;
    }
    std::map<int, std::map<const void*, int>> owners;
    for (auto [one, of] : others) {
      const int realm = realms[of].gone ? 0 : of;
      if (keeping.ids.contains(one))
        continue;
      const int kind = KindOf(ToWrapperTypeInfo(one)->interface_name);
      int at = -1;
      if (kind >= 0)
        for (Node* node : NodesOf(one, ToWrapperTypeInfo(one)))
          if (node)
            if (auto its =
                    keeping.ids.find(static_cast<ScriptWrappable*>(node));
                its != keeping.ids.end() && its->second < kSingle &&
                OwnedOf(node, kind) == one)
              at = its->second;
      if (kind >= 0 && at < 0 && kind != kClassList && kind != kChildren &&
          kind != kChildNodes && kind != kAttributes) {
        auto& all = owners[kind];
        if (all.empty())
          for (size_t n = 0; n < tree.nodes.size(); ++n)
            if (ScriptWrappable* its = OwnedOf(tree.nodes[n], kind))
              all.emplace(its, n);
        if (auto found = all.find(one); found != all.end())
          at = found->second;
      }
      if (at < 0) {
        keeping.ids[one] = kMade + (realm << 16) + realms[realm].made.size();
        realms[realm].made.push_back(one);
        continue;
      }
      keeping.ids[one] = kOwned + owned.size();
      owned.emplace_back(at, kind);
    }
    out.WriteInt(lost);
    KeepParts(tree.nodes, keeping, out);
    KeepBits(tree.nodes, keeping, out);
    out.WriteInt(owned.size());
    for (auto [node, kind] : owned) {
      out.WriteInt(node);
      out.WriteInt(kind);
    }
    std::vector<DedicatedWorker*> workers;
    for (auto [one, of] : others)
      if (std::string_view(ToWrapperTypeInfo(one)->interface_name) == "Worker")
        workers.push_back(
            static_cast<DedicatedWorker*>(static_cast<EventTarget*>(one)));
    WorkersOf() = workers;

    const auto awaited = Awaited(isolate, realms[0].state);
    g_credentials =
        std::ranges::count(awaited, "CredentialsContainer.get", &Asked::name);

    {
      String said("[]");
      if (!formats.empty()) {
        ScriptForbiddenScope::AllowUserAgentScript allowed;
        ScriptState* ours = Ours(frame);
        ScriptState::Scope inside(ours);
        v8::Local<v8::Context> there = ours->GetContext();
        v8::MicrotasksScope quiet(there,
                                  v8::MicrotasksScope::kDoNotRunMicrotasks);
        v8::LocalVector<v8::Value> list(isolate);
        for (auto& [name, one] : formats) {
          v8::Local<v8::Value> pair[] = {
              V8String(isolate, String::FromUtf8(name)), one};
          list.push_back(v8::Array::New(isolate, pair, 2));
        }
        v8::Local<v8::Object> table = Table(ours, 0);
        v8::Local<v8::Value> with[] = {v8::Array::New(isolate, list.data(),
                                                      list.size())},
                             told;
        v8::TryCatch caught(isolate);
        if (table->Get(there, V8AtomicString(isolate, "formats"))
                .ToLocalChecked()
                .As<v8::Function>()
                ->Call(there, table, 1, with)
                .ToLocal(&told))
          said = ToCoreString(isolate, told.As<v8::String>());
        else
          keeping.strange.Add();
      }
      Put(out, said);
      out.WriteInt(values.size());
      out.WriteInt(formats.size());
      for (auto& [name, one] : formats)
        values.push_back(one);
    }

    for (size_t r = 0; r < realms.size(); ++r) {
      auto& made = realms[r].made;

      const bool more =
          !realms[r].gone &&
          (std::ranges::any_of(
               realms[r].window->document()->Timeline().GetAnimations(),
               [](auto& one) {
                 return one && !one->IsCSSAnimation() &&
                        !one->IsCSSTransition();
               }) ||
           std::ranges::any_of(tree.nodes, [&](Node* node) {
             auto* one = DynamicTo<HTMLMediaElement>(node);
             return one && one->GetDocument().domWindow() == realms[r].window &&
                    (one->*Get(TracksOf()));
           }));
      if (made.empty() && !more) {
        Put(out, String("[]"));
        continue;
      }
      ScriptForbiddenScope::AllowUserAgentScript allowed;
      ScriptState* ours = Ours(realms[r].window->GetFrame());
      ScriptState::Scope inside(ours);
      v8::Local<v8::Context> there = ours->GetContext();
      v8::MicrotasksScope quiet(there,
                                v8::MicrotasksScope::kDoNotRunMicrotasks);
      g_keeping = &keeping;
      v8::Local<v8::Object> table = Table(ours, r);
      v8::LocalVector<v8::Value> list(isolate);
      for (auto* one : made) {
        v8::Local<v8::Value> pair[] = {
            V8AtomicString(isolate, ToWrapperTypeInfo(one)->interface_name),
            one->ToV8(ours)};
        list.push_back(v8::Array::New(isolate, pair, 2));
      }
      v8::Local<v8::Value> with[] = {v8::Array::New(isolate, list.data(),
                                                    list.size())},
                           said;
      v8::TryCatch caught(isolate);
      CHECK(table->Get(there, V8AtomicString(isolate, "keep"))
                .ToLocalChecked()
                .As<v8::Function>()
                ->Call(there, table, 1, with)
                .ToLocal(&said))
          << *v8::String::Utf8Value(isolate, caught.Exception());
      g_keeping = nullptr;
      v8::Local<v8::Array> parsed =
          v8::JSON::Parse(there, said.As<v8::String>())
              .ToLocalChecked()
              .As<v8::Array>();
      for (uint32_t n = 0; n < parsed->Length(); ++n)
        if (parsed->Get(there, n).ToLocalChecked()->IsNull()) {
          static const base::NoDestructor<std::set<std::string_view>> brief(
              {"IDBRequest", "IDBOpenDBRequest", "IDBTransaction", "IDBCursor",
               "IDBCursorWithValue", "IDBObjectStore", "IDBIndex", "Response"});
          const bool passes =
              n < made.size() &&
              brief->contains(ToWrapperTypeInfo(made[n])->interface_name);
          (keeping.strange.*(passes ? &Odds::Soon : &Odds::Add))();
        }
      Put(out, ToCoreString(isolate, said.As<v8::String>()));
    }

    base::Pickle ears;
    int heard = 0;
    auto listen = [&](EventTarget* target, int id) {
      EventTargetData* data = target->GetEventTargetData();
      if (!data)
        return;
      for (const AtomicString& type : data->event_listener_map.EventTypes()) {
        for (const auto& one : *data->event_listener_map.Find(type)) {
          EventListener* call = one->Callback();
          auto* listener = DynamicTo<JSEventListener>(call);
          auto* handler = DynamicTo<JSEventHandler>(call);
          if (!listener && !handler)
            continue;
          if (!(listener ? listener->GetWorldForInspector()
                         : handler->GetWorldForInspector())
                   .IsMainWorld())
            continue;
          int kind = listener ? 0 : 1;
          v8::Local<v8::Value> value;
          if (handler && handler->IsEventHandlerForContentAttribute()) {
            kind = 2;
            if (auto* made = (handler->*Get(Compiled())).Get())
              plates.push_back(made->CallbackObject());
          } else
            value = listener ? listener->GetListenerObject(*target)
                             : handler->GetListenerObject(*target);
          ears.WriteInt(id);
          Put(ears, type);
          ears.WriteInt(kind);
          ears.WriteInt((one->Capture() ? 1 : 0) | (one->Passive() ? 2 : 0) |
                        (one->Once() ? 4 : 0) |
                        (one->PassiveSpecified() ? 8 : 0));
          ears.WriteInt(static_cast<int>(values.size()));
          int stop = -1;
          for (auto& ear : AllSignalEars())
            if (ear->target == target && ear->listener == call &&
                ear->type == type && ear->capture == one->Capture() &&
                ear->signal && !ear->signal->aborted()) {
              auto at = keeping.ids.find(static_cast<ScriptWrappable*>(
                  static_cast<EventTarget*>(ear->signal.Get())));
              stop = at == keeping.ids.end() ? -1 : at->second;
              if (stop < 0)
                for (size_t r = 0; r < realms.size() && stop < 0; ++r)
                  for (size_t n = 0; n < realms[r].made.size(); ++n)
                    if (IsKind(realms[r].made[n],
                               V8AbortController::GetWrapperTypeInfo()) &&
                        static_cast<AbortController*>(realms[r].made[n])
                                ->signal() == ear->signal)
                      stop = kMade + (r << 16) + n;
            }
          ears.WriteInt(stop);
          values.push_back(kind == 2 ? v8::Undefined(isolate).As<v8::Data>()
                                     : value.As<v8::Data>());
          ++heard;
        }
      }
    };
    for (size_t n = 0; n < tree.nodes.size(); ++n)
      listen(tree.nodes[n], n);
    for (size_t r = 0; r < realms.size(); ++r) {
      if (realms[r].gone)
        continue;
      listen(realms[r].window, kWindow + r);
      for (size_t n = 0; n < realms[r].singles.size(); ++n)
        if (realms[r].singles[n] && hears(realms[r].singles[n]))
          listen(static_cast<EventTarget*>(realms[r].singles[n]),
                 kSingle + (r << 5) + n);
      for (size_t n = 0; n < realms[r].made.size(); ++n)
        if (hears(realms[r].made[n]))
          listen(static_cast<EventTarget*>(realms[r].made[n]),
                 kMade + (r << 16) + n);
    }

    LateOut late{keeping, {}, values, {}};
    for (auto& realm : realms) {
      if (realm.gone)
        continue;
      KeepLate(realm, tree.nodes, late);
      KeepTimers(realm.window, late.out, values);
      const ScrollOffset at =
          realm.window->GetFrame()->View()->LayoutViewport()->GetScrollOffset();
      const double zoom = realm.window->GetFrame()->LayoutZoomFactor();
      late.out.WriteDouble(at.x() / zoom);
      late.out.WriteDouble(at.y() / zoom);
      late.out.WriteBool(realm.window->GetFrame()->HasStickyUserActivation());
    }
    late.out.WriteBool(window->document()->hidden());

    std::vector<Letter*> letters;
    auto of = [&](const LocalDOMWindow* one) {
      for (size_t r = 0; r < realms.size(); ++r)
        if (realms[r].window == one && !realms[r].gone)
          return static_cast<int>(r);
      return -1;
    };
    for (auto& one : Letters()) {
      if (of(one->window) < 0 ||
          of(To<LocalDOMWindow>(one->event->source()->ToDOMWindow())) < 0)
        keeping.strange.Add();
      else
        letters.push_back(one);
    }
    late.out.WriteInt(letters.size());
    for (Letter* one : letters) {
      late.out.WriteInt(of(one->window));
      late.out.WriteInt(
          of(To<LocalDOMWindow>(one->event->source()->ToDOMWindow())));
      const auto wire =
          one->event->DataAsSerializedScriptValue()->GetWireData();
      late.out.WriteInt(wire.size());
      late.out.WriteBytes(wire);
      late.out.WriteBool(!!one->to);
      Put(late.out, one->to ? one->to->ToString() : String(""));
      Put(late.out, one->event->GetSecurityOrigin()->ToString());
    }

    std::vector<std::tuple<int, int, int>> follow;
    std::vector<std::pair<int, int>> dropped;
    std::vector<v8::Local<v8::Data>> answered;
    std::vector<v8::Local<v8::Data>> asked_all;
    for (auto& one : awaited)
      asked_all.push_back(one.promise);
    const auto known_to_page = asked_all.empty()
                                   ? std::vector<bool>()
                                   : v8::Reach(isolate, values, asked_all);
    for (size_t which = 0; which < awaited.size(); ++which) {
      auto& one = awaited[which];
      answered.push_back(one.promise);
      if (!known_to_page[which] &&
          v8::Unheard(isolate, one.promise.As<v8::Promise>()))
        continue;
      const size_t r =
          std::ranges::find(realms, (one.by->*Get(SolverWorld())).Get(),
                            &Realm::state) -
          realms.begin();
      if (one.name.empty() || late.solvers.contains(one.by) ||
          r == realms.size() || realms[r].gone)
        continue;
      const auto kept = std::ranges::find(values, one.promise);
      const int at = kept - values.begin();
      if (kept == values.end())
        values.push_back(one.promise);
      ScriptState::Scope inside(realms[r].state);
      const v8::Local<v8::Promise> asked = one.promise.As<v8::Promise>(),
                                   letters = FontFaceSetDocument::From(
                                                 *realms[r].window->document())
                                                 ->ready(realms[r].state)
                                                 .V8Promise();
      const v8::Local<v8::Promise> worker =
          realms[r].window->IsSecureContext()
              ? ServiceWorkerContainer::From(*realms[r].window)
                    ->ready(realms[r].state, IGNORE_EXCEPTION)
                    .V8Promise()
              : v8::Local<v8::Promise>();
      if (one.name != "?.?") {
        answered.push_back(one.promise);
        if (const int end = Ending(one.name); end >= 0)
          dropped.emplace_back(at, end);
        else
          keeping.strange.Soon();
        continue;
      }

      answered.push_back(letters);
      if (!worker.IsEmpty())
        answered.push_back(worker);
      if (letters == asked)
        follow.emplace_back(r, 1, at);
      else if (!worker.IsEmpty() && worker == asked)
        follow.emplace_back(r, 0, at);
      else if (const int end = Ending(one.name); end >= 0)
        dropped.emplace_back(at, end);
      else
        keeping.strange.Soon();
    }

    std::vector<std::pair<v8::Local<v8::Function>, v8::Local<v8::Value>>>
        loaded, all_loaded;
    v8::Loaded(isolate, &all_loaded);
    for (auto& one : all_loaded)
      if (ScriptWrappable* native =
              std::string_view(
                  ToWrapperTypeInfo(one.second.As<v8::Object>())
                      ? ToWrapperTypeInfo(one.second.As<v8::Object>())
                            ->interface_name
                      : "") == "ScriptFunctionHolder"
                  ? ToAnyScriptWrappable(isolate, one.second.As<v8::Object>())
                  : nullptr;
          native && keeping.ids.contains(native))
        loaded.push_back(one);

    std::vector<std::pair<v8::Local<v8::Promise>, v8::Local<v8::Function>>>
        waits;
    v8::Waits(isolate, &waits);
    for (auto& [promise, call] : waits) {
      v8::Local<v8::Context> its;
      if (std::ranges::any_of(loaded,
                              [&](auto& one) { return one.first == call; }) ||
          !promise->GetCreationContext(isolate).ToLocal(&its))
        continue;
      if (const int r = realm_of(its);
          r >= 0 ? realms[r].gone
                 : !ScriptState::MaybeFrom(isolate, its) ||
                       !ScriptState::MaybeFrom(isolate, its)
                            ->World()
                            .IsMainWorld())
        continue;
      keeping.strange.Soon();
    }

    std::vector<v8::Local<v8::Function>> usual;
    std::vector<std::array<int, 3>> usual_at;
    for (size_t r = 0; r < realms.size(); ++r)
      for (int n = 0; n < 2; ++n) {
        v8::Local<v8::Value> chrome, call;
        if (!realms[r].state)
          continue;
        v8::TryCatch quiet(isolate);
        auto its = realms[r].state->GetContext();
        v8::Context::Scope inside(its);
        int how = 0;
        if (v8::InnerGlobal(its)
                ->GetRealNamedProperty(its, V8AtomicString(isolate, "chrome"))
                .ToLocal(&chrome) &&
            chrome->IsObject())
          how =
              !chrome.As<v8::Object>()
                      ->GetRealNamedProperty(
                          its, V8AtomicString(isolate, n ? "loadTimes" : "csi"))
                      .ToLocal(&call)
                  ? 1
              : call->IsFunction() &&
                      !v8::DataOf(call.As<v8::Function>()).IsEmpty()
                  ? 3
                  : 2;
        if (how == 3)
          usual.push_back(call.As<v8::Function>());
        usual_at.push_back({static_cast<int>(r * 2 + n), how,
                            static_cast<int>(values.size())});
        if (how > 1)
          values.push_back(call);
      }

    const int loaded_at = values.size();
    for (auto& [call, data] : loaded) {
      values.push_back(call);
      values.push_back(data);
    }
    {
      std::vector<v8::Local<v8::Data>> calls;
      for (auto& one : all_loaded)
        if (std::ranges::find(loaded, one) == loaded.end() &&
            std::ranges::find(usual, one.first) == usual.end())
          calls.push_back(one.first);
      const auto met = v8::Reach(isolate, values, calls);
      for (size_t n = 0; n < met.size(); ++n)
        if (met[n]) {
          keeping.strange.Soon();
        }
    }

    out.WriteInt(values.size());
    out.WriteInt(loaded_at);
    out.WriteInt(loaded.size());
    out.WriteInt(follow.size());
    for (auto& [realm, which, at] : follow) {
      out.WriteInt(realm);
      out.WriteInt(which);
      out.WriteInt(at);
    }
    out.WriteInt(dropped.size());
    for (auto [at, fetch] : dropped) {
      out.WriteInt(at);
      out.WriteInt(fetch);
    }
    out.WriteInt(usual_at.size());
    for (auto [which, how, at] : usual_at) {
      out.WriteInt(which);
      out.WriteInt(how);
      out.WriteInt(at);
    }
    out.WriteInt(heard);
    out.WriteBytes(ears.payload_bytes());
    out.WriteBytes(late.out.payload_bytes());

    std::vector<v8::Local<v8::Data>> known = values;
    known.insert(known.end(), plates.begin(), plates.end());
    known.insert(known.end(), wrappers.begin(), wrappers.end());
    known.insert(known.end(), answered.begin(), answered.end());
    int own = 0;
    const auto left = v8::Without(held, known);

    std::vector<v8::Local<v8::Data>> lists;
    for (auto one : left)
      if (one->IsValue() && one.As<v8::Value>()->IsArray())
        lists.push_back(one);
    const auto given = v8::HeldByKind(isolate, lists, "FrozenArray");

    size_t list = 0;
    for (auto one : left) {
      const bool frozen =
          one->IsValue() && one.As<v8::Value>()->IsArray() && given[list++];

      if (v8::OfScript(one)) {
        ++own;
        continue;
      }
      if (one->IsValue() && one.As<v8::Value>()->IsObject()) {
        auto o = one.As<v8::Object>();
        if (of_before(o)) {
          ++own;
          continue;
        }
        v8::Local<v8::Context> world;
        if (const int r = o->GetCreationContext(isolate).ToLocal(&world)
                              ? realm_of(world)
                              : -1;
            r >= 0 && realms[r].gone && realms[r].window->GetFrame()) {
          ++own;
          continue;
        }
        if (o->GetCreationContext(isolate).ToLocal(&world) &&
            realm_of(world) < 0) {
          ScriptState* its = ScriptState::MaybeFrom(isolate, world);
          if (!its || !its->World().IsMainWorld())
            continue;
        }
        if (o->IsApiWrapper()) {
          const WrapperTypeInfo* kind = ToWrapperTypeInfo(o);
          if (!kind || std::string_view(kind->interface_name) ==
                           "ScriptFunctionHolder") {
            ++own;
            continue;
          }
          if (kind == V8Window::GetWrapperTypeInfo() &&
              keeping.ids.contains(ToAnyScriptWrappable(isolate, o)))
            continue;
        }
        if (o->IsArrayBuffer() || o->IsArrayBufferView()) {
          ++own;
          continue;
        }
        if (frozen) {
          ++own;
          continue;
        }
        if (o->IsPromise() &&
            o.As<v8::Promise>()->State() != v8::Promise::kPending) {
          ++own;
          continue;
        }
        if (g_credentials && !o->IsFunction() &&
            o->HasOwnProperty(context, V8AtomicString(isolate, "response_type"))
                .FromMaybe(false)) {
          ++own;
          continue;
        }
        if (o->IsNativeError() && std::ranges::any_of(dropped, [](auto& one) {
              return one.second == 1;
            })) {
          ++own;
          continue;
        }

        if (o->IsFunction())
          if (auto data = v8::DataOf(o.As<v8::Function>());
              ScriptWrappable* native = Behind(isolate, data))
            if (keeping.ids.contains(native)) {
              ++own;
              continue;
            }
        if (o->IsFunction())
          if (auto data = v8::DataOf(o.As<v8::Function>());
              !data.IsEmpty() && data->IsValue() &&
              data.As<v8::Value>()->IsObject() &&
              data.As<v8::Object>()->IsApiWrapper())
            if (const WrapperTypeInfo* kind =
                    ToWrapperTypeInfo(data.As<v8::Object>());
                kind && std::string_view(kind->interface_name) ==
                            "ScriptFunctionHolder") {
              ++own;
              continue;
            }

      } else {
        if (one->IsValue() && !one.As<v8::Value>()->IsSymbol()) {
          ++own;
          continue;
        }
      }

      keeping.strange.Soon();
    }
    listed = base::TimeTicks::Now();

    for (auto& one : values)
      if (!one.IsEmpty() && one->IsValue() && one.As<v8::Value>()->IsObject()) {
        v8::Local<v8::Context> its;
        if (!one.As<v8::Object>()->GetCreationContext(isolate).ToLocal(&its))
          continue;
        if (ScriptState* state = ScriptState::MaybeFrom(isolate, its);
            state && !state->World().IsMainWorld())
          keeping.strange.Add();
      }

    if (!keeping.strange.empty() && keeping.strange.passes() &&
        base::TimeTicks::Now() - g_asked < kPatient) {
      LetWorkersGo();
      window->GetTaskRunner(TaskType::kInternalDefault)
          ->PostDelayedTask(FROM_HERE,
                            BindOnce(&KeepPage, WrapPersistent(window)),
                            base::Milliseconds(200));
      return;
    }
    if (!keeping.strange.empty()) {
      return Finish({});
    }
    parts_out.resize(1);
    g_spent = true;
    for (auto* one : workers) {
      WorkerThread* thread = ThreadFor(one);
      auto* kept = new WorkerKept;
      auto halt = std::ranges::find_if(
          Halts(), [&](auto& its) { return its->thread == thread; });
      if (!thread || halt == Halts().end())
        keeping.strange.Add();
      else {
        (*halt)->kept = kept;
        (*halt)->goes.Signal();
        if (!kept->done.TimedWait(base::Seconds(4)))
          keeping.strange.Add();
        else {
          keeping.strange.Take(kept->strange);
          parts_out.push_back(std::move(kept->bytes));
        }
      }
    }
    if (Expects())
      keeping.strange.Add();
    if (!keeping.strange.empty()) {
      return Finish({});
    }

    for (auto& [name, one] : formats)
      v8::Hollow(one);
    for (auto& [call, data] : all_loaded)
      v8::Load(call, v8::Local<v8::Value>());

    std::vector<v8::Global<v8::Context>> worlds;
    worlds.emplace_back(isolate, context);
    blob = v8::WriteMemory(
        isolate, worlds, kept, {values}, {{}, {KeepField, &keeping}},
        {{}, {KeepData, &keeping}},
        {v8::SerializeAPIWrapperCallback(),
         v8::SerializeAPIWrapperCallback(KeepWrapper, &keeping)},
        7);
  }

  if (v8::LeftBehind())
    keeping.strange.Add();
  if (!keeping.strange.empty()) {
    delete[] blob.data;
    return Finish({});
  }

  parts_out[0] = Part(out, blob);
  Finish(Pack(parts_out));
}

#include "engine/rest_worker.inc"

void KeepPage(LocalDOMWindow* window) {
  if (!window->GetFrame())
    return Finish({});

  if (base::TimeTicks::Now() - g_asked < kPatient &&
      std::ranges::any_of(
          Page::OrdinaryPages(),
          [&](Page* one) {
            auto* main = DynamicTo<LocalFrame>(one->MainFrame());
            return one != window->GetFrame()->GetPage() && main &&
                   main->DomWindow() &&
                   main->DomWindow()->Url().ProtocolIsInHttpFamily();
          })) {
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(FROM_HERE,
                          BindOnce(&KeepPage, WrapPersistent(window)),
                          base::Milliseconds(10));
    return;
  }
  v8::Isolate* isolate = window->GetIsolate();
  LetGo();
  v8::Sweep(isolate);
  v8::HandleScope scope(isolate);
  ScriptForbiddenScope::AllowUserAgentScript allowed;
  ScriptState* ours = Ours(window->GetFrame());
  ScriptState::Scope inside(ours);
  v8::Local<v8::Context> there = ours->GetContext();
  auto next = [&] {
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostTask(FROM_HERE, BindOnce(&KeepNow, WrapPersistent(window)));
  };
  static int waited = 0;
  if (v8::Cleaning(isolate) && ++waited < 40) {
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(FROM_HERE,
                          BindOnce(&KeepPage, WrapPersistent(window)),
                          base::Milliseconds(15));
    return;
  }
  std::vector<v8::Local<v8::Object>> alive;
  int strange = 0;
  std::vector<std::pair<std::string, v8::Local<v8::Object>>> formats;
  v8::Alive(isolate, &alive, &strange, &formats);
  Read().clear();
  Ports().clear();
  Workers().clear();
  for (auto one : alive)
    if (ScriptWrappable* native = Behind(isolate, one)) {
      if (IsKind(native, V8MessagePort::GetWrapperTypeInfo()))
        if (auto* port =
                static_cast<MessagePort*>(static_cast<EventTarget*>(native));
            (port->*Get(PortOther())).Get() ||
            !OtherEnd((port->*Get(PortWire())).id()).is_empty())
          Ports().push_back(port);
      if (IsKind(native, V8Worker::GetWrapperTypeInfo()) &&
          static_cast<DedicatedWorker*>(static_cast<EventTarget*>(native))
              ->GetExecutionContext() &&
          !Workers().Contains(
              static_cast<DedicatedWorker*>(static_cast<EventTarget*>(native))))
        Workers().push_back(
            static_cast<DedicatedWorker*>(static_cast<EventTarget*>(native)));
    }
  v8::LocalVector<v8::Value> list(isolate);
  std::vector<const void*> blobs;
  for (auto one : alive)
    if (ScriptWrappable* native = Behind(isolate, one);
        native &&
        (IsKind(native, V8Blob::GetWrapperTypeInfo()) ||
         IsKind(native, V8Response::GetWrapperTypeInfo())) &&
        std::ranges::find(blobs, native) == blobs.end()) {
      blobs.push_back(native);
      list.push_back(native->ToV8(ours));
    }
  if (AddressesSize() > kLargestAddress) {
    return Finish({});
  }
  for (auto& [of, mine] : Addresses())
    for (auto& [url, blob] : *mine)
      if (ScriptWrappable* native = blob.Get();
          std::ranges::find(blobs, native) == blobs.end()) {
        blobs.push_back(native);
        list.push_back(native->ToV8(ours));
      }
  if (blobs.empty())
    return next();
  static base::NoDestructor<std::vector<const void*>> order;
  *order = blobs;
  v8::MicrotasksScope soon(there, v8::MicrotasksScope::kRunMicrotasks);
  v8::Local<v8::Object> table = Table(ours, 0);
  v8::Local<v8::Value> with[] = {v8::Array::New(isolate, list.data(),
                                                list.size())},
                       said;
  if (!table->Get(there, V8AtomicString(isolate, "read"))
           .ToLocalChecked()
           .As<v8::Function>()
           ->Call(there, table, 1, with)
           .ToLocal(&said))
    return next();
  std::ignore = said.As<v8::Promise>()->Then(
      there,
      v8::Function::New(there, [](const v8::FunctionCallbackInfo<v8::Value>&
                                      info) {
        v8::Isolate* isolate = info.GetIsolate();
        v8::Local<v8::Context> there = isolate->GetCurrentContext();
        auto all = info[0].As<v8::Array>();
        for (uint32_t n = 0; n < all->Length(); ++n)
          if (auto one = all->Get(there, n).ToLocalChecked(); one->IsString())
            Read()[order->at(n)] = ToCoreString(isolate, one.As<v8::String>());
        LocalDOMWindow* window = ToLocalDOMWindow(there);
        window->GetTaskRunner(TaskType::kInternalDefault)
            ->PostTask(FROM_HERE, BindOnce(&KeepNow, WrapPersistent(window)));
      }).ToLocalChecked());
}

bool IsWaking(LocalDOMWindow* window) {
  if (!Saved().blob || !window || Saved().finished)
    return false;
  const std::string url = window->Url().GetString().Utf8();
  if (!Saved().done && window->GetFrame() &&
      window->GetFrame()->IsMainFrame() &&
      window->Url().ProtocolIsInHttpFamily() && url != Saved().url) {
    Saved().finished = true;
    return false;
  }
  if (Saved().done && window->GetFrame() && window->GetFrame()->IsMainFrame() &&
      Saved().windows && !Saved().windows->empty() &&
      window != Saved().windows->at(0))
    return false;
  if (Saved().done && window->Url().GetString() == "about:srcdoc")
    return true;
  return url == Saved().url ||
         (window->GetFrame() && !window->GetFrame()->IsMainFrame() &&
          Saved().frames.contains(url));
}
bool WakingNow() {
  return IsMainThread() && Saved().blob && Saved().opening >= 0;
}

v8::StartupData* WakeMemory() {
  thread_local v8::StartupData data;
  if ((!IsMainThread() && !t_saved) || !Saved().blob)
    return nullptr;
  data = {Saved().blob, Saved().size};
  return &data;
}

void OpenTemplates(v8::Isolate* isolate) {
  v8::HandleScope scope(isolate);
  auto* mine = V8PerIsolateData::From(isolate);
  auto& page = Saved();
  auto& in = page.in;
  int at = 0;
  int64_t key;
  for (int n = TakeInt(in); n > 0; --n) {
    int64_t place, call, shape;
    CHECK(in.ReadInt64(&place) && in.ReadInt64(&call) && in.ReadInt64(&shape));
    auto** table = const_cast<const void**>(Here<const void*>(place));
    if (UNSAFE_BUFFERS(!table[0] && !table[1])) {
      UNSAFE_BUFFERS(table[0] = Here<const void>(call));
      UNSAFE_BUFFERS(table[1] = Here<const void>(shape));
    }
  }
  for (int n = TakeInt(in); n > 0; --n) {
    bool maker;
    CHECK(in.ReadInt64(&key) && in.ReadBool(&maker));
    v8::Local<v8::Template> one;
    if (maker)
      one = isolate->GetDataFromSnapshotOnce<v8::FunctionTemplate>(at++)
                .ToLocalChecked();
    else
      one = isolate->GetDataFromSnapshotOnce<v8::ObjectTemplate>(at++)
                .ToLocalChecked();
    if (IsMainThread())
      mine->AddV8Template(DOMWrapperWorld::MainWorld(isolate),
                          Here<const void>(key), one);
    else
      (mine->*Get(OtherPlans()))
          .insert(Here<const void>(key),
                  v8::Eternal<v8::Template>(isolate, one));
  }
  auto& names = (*(mine->*Get(Names()))).*Get(NameMap());
  for (int n = TakeInt(in); n > 0; --n) {
    CHECK(in.ReadInt64(&key));
    names.insert(
        Here<const void>(key),
        v8::Eternal<v8::Private>(
            isolate, isolate->GetDataFromSnapshotOnce<v8::Private>(at++)
                         .ToLocalChecked()));
  }
  page.realms = TakeInt(in);
  for (int r = 0; r < page.realms; ++r) {
    page.contexts.push_back(TakeInt(in));
    page.makers.emplace_back(page.contexts.back() + 1, std::vector<int64_t>());
    for (int n = TakeInt(in); n > 0; --n) {
      CHECK(in.ReadInt64(&key));
      page.makers.back().second.push_back(key);
    }
  }
}

v8::Local<v8::Context> OpenContext(v8::Isolate* isolate,
                                   v8::Local<v8::Object> proxy,
                                   Document* document) {
  auto& page = Saved();
  if (page.opening > 0) {
    v8::Local<v8::Context> its =
        page.values[page.contexts[page.opening]].Get(isolate).As<v8::Context>();
    v8::MicrotaskQueue* queue =
        document->GetExecutionContext()->GetMicrotaskQueue();
    v8::AdoptWorld(isolate, its, queue);
    return its;
  }
  const WakingHere here;
  return v8::Context::FromSnapshot(
             isolate, 0, v8::DeserializeInternalFieldsCallback(), nullptr,
             proxy, document->GetExecutionContext()->GetMicrotaskQueue(),
             v8::DeserializeContextDataCallback(),
             v8::DeserializeAPIWrapperCallback(OpenWrapper, nullptr))
      .ToLocalChecked();
}

void OpenMakers(ScriptState* state) {
  auto& page = Saved();
  v8::Isolate* isolate = state->GetIsolate();
  if (page.values.empty()) {
    for (int n = 0, count = IsMainThread() ? TakeInt(page.in)
                                           : v8::DataCount(state->GetContext());
         n < count; ++n) {
      v8::Local<v8::Data> one;
      if (!state->GetContext()->GetDataFromSnapshotOnce<v8::Data>(n).ToLocal(
              &one))
        one = v8::Undefined(isolate);
      page.values.emplace_back(isolate, one);
    }
  }
  auto& makers = state->PerContextData()->*Get(Constructors());
  auto& [at, keys] = page.makers[page.opening];
  for (size_t n = 0; n < keys.size(); ++n)
    makers.insert(
        Here<const WrapperTypeInfo>(keys[n]),
        TraceWrapperV8Reference<v8::Function>(
            isolate, page.values[at + n].Get(isolate).As<v8::Function>()));
}

Node* FilmNode(int n) {
  return Saved().nodes && n < static_cast<int>(Saved().nodes->size())
             ? Saved().nodes->at(n).Get()
             : nullptr;
}

void OpenRest();

void OpenOthers();

bool g_undressed = false;
void HoldDrawing(LocalDOMWindow* window, bool on) {
  if (!window || !window->GetFrame() || !window->GetFrame()->View())
    return;
  g_undressed = on;
  if (on)
    window->GetFrame()->View()->SetLifecycleUpdatesThrottledForTesting(true);
  else
    window->GetFrame()->View()->BeginLifecycleUpdates();
}

void WhenDressed(bool fonts) {
  auto& page = Saved();
  bool waits = false;
  if (page.finished)
    return;

  for (int r = 0; r < static_cast<int>(page.windows->size()); ++r)
    if (page.owners[r] != -2 && !page.windows->at(r)->GetFrame()) {
      page.finished = true;
      page.windows->at(0)
          ->GetTaskRunner(TaskType::kInternalDefault)
          ->PostTask(FROM_HERE, BindOnce(&LetGo));
      return Woken(false);
    }
  if (page.dressing.is_null()) {
    page.dressing = base::TimeTicks::Now();
    if (fonts) {
      OpenGiven();
      for (int r = 0; r < page.realms; ++r)
        if (page.owners[r] != -2)
          page.windows->at(r)->document()->UpdateStyleAndLayout(
              DocumentUpdateReason::kUnknown);
      for (int r = 0; r < page.realms; ++r)
        if (page.owners[r] != -2)
          HoldDrawing(page.windows->at(r), false);
    }
  }
  if (!fonts)
    for (Node* node : *page.nodes)
      if (auto* link = DynamicTo<HTMLLinkElement>(node);
          link && link->isConnected() && link->GetDocument().GetFrame() &&
          !link->sheet() && link->StyleSheetIsLoading()) {
        waits = true;
        break;
      }
  if (fonts)
    for (int r = 0; r < page.realms; ++r)
      if (page.owners[r] != -2) {
        Document& document = *page.windows->at(r)->document();
        if (!document.GetFrame())
          continue;
        document.UpdateStyleAndLayout(DocumentUpdateReason::kUnknown);
        if (FontFaceSetDocument::From(document)->status().AsEnum() ==
            V8FontFaceSetLoadStatus::Enum::kLoading)
          waits = true;
      }
  if (fonts && g_calm > 0 &&
      base::TimeTicks::Now() - page.dressing < base::Milliseconds(120))
    waits = true;
  if (waits &&
      base::TimeTicks::Now() - page.dressing < base::Milliseconds(1200)) {
    page.windows->at(0)
        ->GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(FROM_HERE, BindOnce(&WhenDressed, fonts),
                          base::Milliseconds(8));
    return;
  }

  page.dressing = {};
  if (fonts)
    OpenRest();
  else
    OpenOthers();
}

void OpenOthers() {
  auto& page = Saved();
  page.made_nodes = base::TimeTicks::Now();
  auto& in = page.in;
  Document& document = *page.papers->at(0);
  {
    ScriptForbiddenScope no_script;
    for (int n = TakeInt(in); n > 0; --n)
      ReadNode(*page.papers->at(TakeInt(in)), in, nullptr);
  }
  page.lost = MakeGarbageCollected<GCedHeapVector<Member<LocalDOMWindow>>>();
  for (int n = TakeInt(in); n > 0; --n) {
    auto* element = MakeGarbageCollected<HTMLIFrameElement>(document);
    document.documentElement()->AppendChild(element);
    auto* inside = DynamicTo<LocalFrame>(element->ContentFrame());
    page.lost->push_back(inside ? inside->DomWindow() : nullptr);
    auto* window_of = inside ? inside->DomWindow() : nullptr;
    auto* proxy =
        inside
            ? inside->GetWindowProxyManager()->GetWindowProxyMaybeUninitialized(
                  DOMWrapperWorld::MainWorld(window_of->GetIsolate()))
            : nullptr;
    element->remove(IGNORE_EXCEPTION);
    if (proxy) {
      (proxy->*Get(Proxy())).Reset();
      (static_cast<ScriptWrappable*>(static_cast<DOMWindow*>(window_of))
           ->*Get(Wrapper()))
          .Reset();
      (static_cast<ScriptWrappable*>(window_of->document())->*Get(Wrapper()))
          .Reset();
    }
  }
  OpenParts(in);
  OpenBits(in);
  for (int n = TakeInt(in), at = kOwned; n > 0; --n) {
    const int node = TakeInt(in);
    page.owned[at++] = {node, TakeInt(in)};
  }
  CHECK(Take(in, page.formats));
  page.formats_at = TakeInt(in);
  page.formats_count = TakeInt(in);
  page.left = 1;
  for (int r = 0; r < page.realms; ++r) {
    String text;
    CHECK(Take(in, text));
    page.texts.push_back(text);
    page.built.push_back(
        MakeGarbageCollected<GCedHeapVector<Member<ScriptWrappable>>>());
  }
  v8::Isolate* isolate = document.GetExecutionContext()->GetIsolate();
  v8::HandleScope scope(isolate);
  for (int r = 0; r < page.realms; ++r) {
    if (page.texts[r] == "[]" &&
        std::ranges::none_of(FilmPlaces(),
                             [&](const auto& one) { return one.paper == r; }))
      continue;
    ScriptForbiddenScope::AllowUserAgentScript allowed;
    ScriptState* ours = Ours(page.windows->at(r)->GetFrame());
    ScriptState::Scope inside(ours);
    v8::Local<v8::Context> there = ours->GetContext();
    v8::MicrotasksScope soon(there, v8::MicrotasksScope::kRunMicrotasks);
    v8::TryCatch caught(isolate);
    v8::Local<v8::Object> table = Table(ours, r);
    v8::Local<v8::Value> with[] = {V8String(isolate, page.texts[r])}, said;
    CHECK(table->Get(there, V8AtomicString(isolate, "open"))
              .ToLocalChecked()
              .As<v8::Function>()
              ->Call(there, table, 1, with)
              .ToLocal(&said))
        << *v8::String::Utf8Value(isolate, caught.Exception());
    ++page.left;
    std::ignore = said.As<v8::Promise>()->Then(
        there,
        v8::Function::New(there, [](const v8::FunctionCallbackInfo<v8::Value>&
                                        info) {
          v8::Isolate* isolate = info.GetIsolate();
          v8::Local<v8::Context> there = isolate->GetCurrentContext();
          LocalDOMWindow* window = ToLocalDOMWindow(there);
          auto& page = Saved();
          const int realm =
              std::ranges::find(*page.windows, window) - page.windows->begin();
          v8::Local<v8::Array> all = info[0].As<v8::Array>();
          for (uint32_t n = 0; n < all->Length(); ++n)
            page.built[realm]->push_back(
                Behind(isolate, all->Get(there, n).ToLocalChecked()));
          if (!--page.left)
            page.windows->at(0)
                ->GetTaskRunner(TaskType::kInternalDefault)
                ->PostTask(FROM_HERE, BindOnce(&WhenDressed, true));
        }).ToLocalChecked());
  }
  if (!--page.left)
    WhenDressed(true);
}

void OpenPapers() {
  auto& page = Saved();
  auto& in = page.in;
  LocalDOMWindow* window = page.windows->at(0);
  while (page.next < page.documents) {
    const int n = page.next;
    Document* document = nullptr;
    if (n && n < page.realms) {
      if (page.owners[n] == -2 && !page.stand_ins.contains(n)) {
        auto* element =
            MakeGarbageCollected<HTMLIFrameElement>(*window->document());
        page.stand_ins[n] = element;
        window->document()->documentElement()->AppendChild(element);
      }
      auto* owner =
          page.owners[n] == -2
              ? static_cast<HTMLFrameOwnerElement*>(page.stand_ins[n].Get())
              : DynamicTo<HTMLFrameOwnerElement>(
                    page.nodes->at(page.owners[n]).Get());
      if (owner && !page.tries)
        owner->LoadImmediatelyIfLazy();
      auto* frame =
          owner ? DynamicTo<LocalFrame>(owner->ContentFrame()) : nullptr;
      if ((!frame || !frame->GetDocument()->LoadEventFinished() ||
           (frame->GetDocument()->IsInitialEmptyDocument() &&
            !page.firsts[n])) &&
          ++page.tries < 200) {
        window->GetTaskRunner(TaskType::kInternalDefault)
            ->PostDelayedTask(FROM_HERE, BindOnce(&OpenPapers),
                              base::Milliseconds(5));
        return;
      }
      if (!frame) {
        return Woken(false);
      }

      page.tries = 0;
      page.windows->push_back(frame->DomWindow());
      HoldDrawing(frame->DomWindow(), true);
      document = frame->GetDocument();
      if (!page.written[n].empty())
        document->SetURL(KURL(String::FromUtf8(page.written[n])));
    } else {
      document = n ? nullptr : window->document();
    }
    bool html;
    CHECK(in.ReadBool(&html));
    if (!document)
      document = html ? window->document()->implementation().createHTMLDocument(
                            String())
                      : static_cast<Document*>(
                            window->document()->implementation().createDocument(
                                g_null_atom, g_null_atom, nullptr,
                                ASSERT_NO_EXCEPTION));
    page.papers->push_back(document);
    if (n < page.realms) {
      Vector<network::mojom::blink::ContentSecurityPolicyPtr> rules;
      for (const std::string& bytes : page.allowed[n]) {
        network::mojom::blink::ContentSecurityPolicyPtr one;
        CHECK(network::mojom::blink::ContentSecurityPolicy::Deserialize(
            base::as_byte_span(bytes), &one));
        rules.push_back(std::move(one));
      }
      LocalDOMWindow* its = document->domWindow();
      auto* csp = MakeGarbageCollected<ContentSecurityPolicy>();
      csp->AddPolicies(std::move(rules));
      its->SetContentSecurityPolicy(csp);
      csp->BindToDelegate(its->GetContentSecurityPolicyDelegate());
    }
    document->RemoveChildren();
    if (n < page.realms && document->domWindow()) {
      OpenFilmsOf(n, document->domWindow());
      if (!OpenAddressesOf(n, document->domWindow())) {
        return Woken(false);
      }
    }
    ScriptForbiddenScope no_script;
    ReadNode(*document, in, document);

    ++page.next;
  }
  WhenDressed(false);
}

void OpenPage(LocalDOMWindow* window) {
  auto& page = Saved();
  LocalFrame* frame = window->GetFrame();
  if (page.done || !frame || !frame->IsMainFrame())
    return;
  page.done = true;
  page.begun = base::TimeTicks::Now();
  auto& in = page.in;
  page.nodes = MakeGarbageCollected<GCedHeapVector<Member<Node>>>();
  page.papers = MakeGarbageCollected<GCedHeapVector<Member<Document>>>();
  page.windows = MakeGarbageCollected<GCedHeapVector<Member<LocalDOMWindow>>>();
  page.hold = MakeGarbageCollected<GCedHeapVector<Member<ScriptWrappable>>>();
  page.windows->push_back(window);
  HoldDrawing(window, true);
  auto& paint = PaintTiming::From(*window->document()).*Get(Painted());
  paint.first_paint_ = paint.first_paint_presentation_ =
      paint.first_image_paint_ = paint.first_image_paint_presentation_ =
          paint.first_contentful_paint_ =
              paint.first_contentful_paint_presentation_ =
                  base::TimeTicks::Now();
  for (int n = 0; n < page.realms; ++n) {
    bool first;
    std::string url;
    page.owners.push_back(TakeInt(in));
    CHECK(in.ReadBool(&first) && in.ReadString(&url));
    page.firsts.push_back(first);
    page.written.push_back(url);
  }
  for (int n = 0; n < page.realms; ++n) {
    page.allowed.emplace_back();
    for (int k = TakeInt(in); k > 0; --k) {
      auto bytes = in.ReadData();
      CHECK(bytes);
      page.allowed.back().emplace_back(base::as_string_view(*bytes));
    }
  }
  for (int n = TakeInt(in); n > 0; --n)
    page.away.push_back(TakeInt(in));
  OpenFilms(in);
  OpenAddresses(in);
  page.documents = TakeInt(in);
  OpenPapers();
}

void OpenRest() {
  auto& page = Saved();
  auto& in = page.in;
  page.made_others = base::TimeTicks::Now();
  v8::Isolate* isolate = page.windows->at(0)->GetIsolate();
  v8::HandleScope scope(isolate);
  for (int r = 0; r < page.realms; ++r)
    if (page.owners[r] == -2) {
      (static_cast<ScriptWrappable*>(
           static_cast<DOMWindow*>(page.windows->at(r).Get()))
           ->*Get(Wrapper()))
          .Reset();
      (static_cast<ScriptWrappable*>(page.windows->at(r)->document())
           ->*Get(Wrapper()))
          .Reset();
    }
  std::vector<ScriptState*> states;
  for (int r = 0; r < page.realms; ++r) {
    LocalFrame* frame = page.windows->at(r)->GetFrame();
    if (page.owners[r] == -2 && page.contexts[r] < 0) {
      states.push_back(nullptr);
      continue;
    }
    if (page.owners[r] == -2) {
      v8::Local<v8::Context> its =
          page.values[page.contexts[r]].Get(isolate).As<v8::Context>();
      v8::AdoptWorld(isolate, its, page.windows->at(r)->GetMicrotaskQueue());
      its->SetSecurityToken(states[0]->GetContext()->GetSecurityToken());
      states.push_back(MakeGarbageCollected<ScriptStateImpl>(
          its, &DOMWrapperWorld::MainWorld(isolate), *page.windows->at(r)));
      Fasten(isolate,
             static_cast<ScriptWrappable*>(
                 static_cast<DOMWindow*>(page.windows->at(r).Get())),
             its->Global());
      continue;
    }
    frame->GetWindowProxyManager()
        ->GetWindowProxyMaybeUninitialized(DOMWrapperWorld::MainWorld(isolate))
        ->ClearForNavigation();
    if (r)
      (frame->GetWindowProxyManager()->GetWindowProxyMaybeUninitialized(
           DOMWrapperWorld::MainWorld(isolate))
           ->*Get(Proxy()))
          .Reset();
    page.opening = r;
    states.push_back(ToScriptStateForMainWorld(frame));
    page.opening = -1;
  }
  if (!page.tasks.empty()) {
    ScriptState* ours = Ours(page.windows->at(0)->GetFrame());
    ScriptState::Scope inside(ours);
    v8::Local<v8::Value> made;
    for (auto& one : page.tasks)
      if (v8::Script::Compile(ours->GetContext(),
                              v8::String::NewFromUtf8Literal(
                                  isolate, "console.createTask('task')"))
              .ToLocalChecked()
              ->Run(ours->GetContext())
              .ToLocal(&made))
        v8::MoveTask(isolate, made.As<v8::Object>(), one.Get(isolate));
    page.tasks.clear();
  }
  for (auto& [n, element] : page.stand_ins) {
    LocalFrame* frame = page.windows->at(n)->GetFrame();
    auto* proxy =
        frame
            ? frame->GetWindowProxyManager()->GetWindowProxyMaybeUninitialized(
                  DOMWrapperWorld::MainWorld(isolate))
            : nullptr;
    element->remove(IGNORE_EXCEPTION);
    if (!proxy)
      continue;
    if (states[n]) {
      states[n]->DisposePerContextData();
      (proxy->*Get(Proxy())).Reset(isolate, states[n]->GetContext()->Global());
    } else
      (proxy->*Get(Proxy())).Reset();
  }
  for (size_t n = 0; n < page.away.size(); ++n) {
    auto at = page.waiting.find(kAway + n);
    Frame* frame = AwayFrame(n);
    if (at == page.waiting.end() || !frame)
      continue;
    auto* manager = frame->GetWindowProxyManager();
    manager->ClearForNavigation();
    auto* proxy = manager->GetWindowProxyMaybeUninitialized(
        DOMWrapperWorld::MainWorld(isolate));
    (proxy->*Get(Proxy())).Reset(isolate, at->second.Get(isolate));
    proxy->*Get(ProxyState()) = std::remove_reference_t<
        decltype(proxy->*Get(ProxyState()))>::kGlobalObjectIsDetached;
    manager->GetWindowProxy(DOMWrapperWorld::MainWorld(isolate));
    page.waiting.erase(at);
  }
  const base::TimeTicks waked = base::TimeTicks::Now();
  ScriptState::Scope entered(states[0]);
  std::vector<v8::Local<v8::Value>> values;
  for (auto& one : page.values) {
    v8::Local<v8::Data> data = one.Get(isolate);
    values.push_back(data->IsValue() ? data.As<v8::Value>()
                                     : v8::Undefined(isolate).As<v8::Value>());
  }
  page.loaded_at = TakeInt(in);
  page.loaded_count = TakeInt(in);
  for (int n = TakeInt(in); n > 0; --n) {
    const int realm = TakeInt(in), which = TakeInt(in), at = TakeInt(in);
    LocalDOMWindow* its = page.windows->at(realm);
    ScriptState::Scope inside(states[realm]);
    v8::Local<v8::Promise> now =
        which ? FontFaceSetDocument::From(*its->document())
                    ->ready(states[realm])
                    .V8Promise()
              : ServiceWorkerContainer::From(*its)
                    ->ready(states[realm], IGNORE_EXCEPTION)
                    .V8Promise();
    if (!now.IsEmpty())
      std::ignore = values[at].As<v8::Promise::Resolver>()->Resolve(
          states[realm]->GetContext(), now);
  }
  for (int n = TakeInt(in); n > 0; --n) {
    const int at = TakeInt(in), fetch = TakeInt(in);
    page.windows->at(0)
        ->GetTaskRunner(TaskType::kNetworking)
        ->PostTask(
            FROM_HERE,
            BindOnce(
                [](int at, int fetch) {
                  auto& page = Saved();
                  v8::Isolate* isolate = page.windows->at(0)->GetIsolate();
                  v8::HandleScope scope(isolate);
                  auto promise =
                      page.values[at].Get(isolate).As<v8::Promise::Resolver>();
                  v8::Local<v8::Context> its;
                  if (!promise->GetCreationContext(isolate).ToLocal(&its))
                    return;
                  ScriptState* state = ScriptState::From(isolate, its);
                  if (!state->ContextIsValid())
                    return;
                  ScriptState::Scope inside(state);
                  v8::MicrotasksScope after(
                      its, v8::MicrotasksScope::kRunMicrotasks);
                  if (fetch == 2) {
                    std::ignore = promise->Resolve(
                        its,
                        V8String(isolate, Notification::permission(
                                              ExecutionContext::From(state))
                                              .AsString()));
                    return;
                  }
                  std::ignore = promise->Reject(
                      its, fetch ? v8::Exception::TypeError(
                                       V8String(isolate, "Failed to fetch"))
                                 : V8ThrowDOMException::CreateOrEmpty(
                                       isolate, DOMExceptionCode::kAbortError,
                                       "The operation was aborted."));
                },
                at, fetch));
  }
  for (int n = 0; n < page.loaded_count; ++n)
    v8::Load(values[page.loaded_at + 2 * n].As<v8::Function>(),
             values[page.loaded_at + 2 * n + 1]);
  for (int n = TakeInt(in); n > 0; --n) {
    const int which = TakeInt(in), how = TakeInt(in), at = TakeInt(in);
    v8::Local<v8::Value> chrome, call;
    auto name = V8AtomicString(isolate, which % 2 ? "loadTimes" : "csi");
    if (!states[which / 2])
      continue;
    auto its = states[which / 2]->GetContext();
    v8::Context::Scope inside(its);
    v8::TryCatch quiet(isolate);
    const bool over = page.owners[which / 2] == -2;
    if (over && how != 3)
      continue;
    if (over)
      its = states[0]->GetContext();
    auto global = v8::InnerGlobal(its);
    if (how < 3 &&
        global->GetRealNamedProperty(its, V8AtomicString(isolate, "chrome"))
            .ToLocal(&chrome) &&
        chrome->IsObject())
      std::ignore =
          !how       ? global->Delete(its, V8AtomicString(isolate, "chrome"))
          : how == 1 ? chrome.As<v8::Object>()->Delete(its, name)
                     : chrome.As<v8::Object>()->Set(its, name, values[at]);
    if (how < 3)
      continue;
    if (v8::InnerGlobal(its)
            ->GetRealNamedProperty(its, V8AtomicString(isolate, "chrome"))
            .ToLocal(&chrome) &&
        chrome->IsObject() &&
        chrome.As<v8::Object>()->GetRealNamedProperty(its, name).ToLocal(
            &call) &&
        call->IsFunction() && call != values[at])
      if (auto data = v8::DataOf(call.As<v8::Function>()); !data.IsEmpty()) {
        v8::Load(values[at].As<v8::Function>(), data);
        if (!over) {
          v8::MicrotasksScope quiet(its,
                                    v8::MicrotasksScope::kDoNotRunMicrotasks);
          std::ignore = chrome.As<v8::Object>()->Set(its, name, values[at]);
        }
      }
  }
  if (page.formats_count) {
    ScriptForbiddenScope::AllowUserAgentScript allowed;
    ScriptState* ours = Ours(page.windows->at(0)->GetFrame());
    ScriptState::Scope inside(ours);
    v8::Local<v8::Context> there = ours->GetContext();
    v8::MicrotasksScope quiet(there, v8::MicrotasksScope::kDoNotRunMicrotasks);
    v8::Local<v8::Object> table = Table(ours, 0);
    v8::Local<v8::Value> with[] = {V8String(isolate, page.formats)}, made;
    if (table->Get(there, V8AtomicString(isolate, "reformat"))
            .ToLocalChecked()
            .As<v8::Function>()
            ->Call(there, table, 1, with)
            .ToLocal(&made))
      for (int n = 0; n < page.formats_count; ++n)
        if (auto one = made.As<v8::Array>()->Get(there, n).ToLocalChecked();
            one->IsObject())
          v8::Refill(values[page.formats_at + n].As<v8::Object>(),
                     one.As<v8::Object>());
  }
  const int heard = TakeInt(in);
  struct Ear {
    int id;
    String type;
    int kind, how, at, stop;
  };
  std::vector<Ear> ears;
  for (int n = 0; n < heard; ++n) {
    Ear e;
    e.id = TakeInt(in);
    CHECK(Take(in, e.type));
    e.kind = TakeInt(in);
    e.how = TakeInt(in);
    e.at = TakeInt(in);
    e.stop = TakeInt(in);
    ears.push_back(e);
  }
  for (const Ear& e : ears) {
    if (e.kind == 2)
      continue;
    EventTarget* target = TargetOf(e.id);
    if (!target)
      continue;
    const AtomicString type(e.type);
    if (e.kind == 1) {
      target->SetAttributeEventListener(
          type,
          JSEventHandler::CreateOrNull(
              values[e.at],
              type == event_type_names::kError
                  ? JSEventHandler::HandlerType::kOnErrorEventHandler
              : type == event_type_names::kBeforeunload
                  ? JSEventHandler::HandlerType::kOnBeforeUnloadEventHandler
                  : JSEventHandler::HandlerType::kEventHandler));
      continue;
    }
    AddEventListenerOptionsResolved how;
    how.SetCapture(e.how & 1);
    if (e.how & 8)
      how.SetPassive(e.how & 2);
    how.SetOnce(e.how & 4);
    if (ScriptWrappable* stop = NativeOf(e.stop))
      how.SetSignal(IsKind(stop, V8AbortSignal::GetWrapperTypeInfo())
                        ? static_cast<AbortSignal*>(stop)
                        : static_cast<AbortController*>(stop)->signal());
    target->addEventListener(
        type,
        JSEventListener::CreateOrNull(
            V8EventListener::Create(values[e.at].As<v8::Object>())),
        how);
  }
  for (Node* node : *page.nodes)
    if (auto* element = DynamicTo<Element>(node);
        element && element->FastHasAttribute(html_names::kElementtimingAttr))
      TimedBefore().insert(element);
  auto* places = MakeGarbageCollected<Places>();
  for (int r = 0; r < page.realms; ++r) {
    LocalDOMWindow* window = page.windows->at(r);
    if (page.owners[r] == -2) {
      if (Saved().waiting.contains(kSingle + (r << 5) + 8))
        Bind(isolate, kSingle + (r << 5) + 8,
             GlobalTrustedTypes::trustedTypes(states[r], *window));
      continue;
    }
    ScriptState::Scope inside(states[r]);
    Bind(isolate, kSingle + (r << 5) + 8,
         GlobalTrustedTypes::trustedTypes(states[r], *window));
    OpenClock(window, in);
    OpenLate(states[r], window, in, values);
    CHECK(OpenTimers(states[r], window, in, values));
    double x, y;
    bool touched;
    CHECK(in.ReadDouble(&x) && in.ReadDouble(&y) && in.ReadBool(&touched));
    if (touched)
      window->GetFrame()->SetStickyUserActivationState();
    window->document()->UpdateStyleAndLayout(DocumentUpdateReason::kUnknown);
    places->nodes.push_back(window->document());
    places->at.push_back(
        ScrollOffset(x * window->GetFrame()->LayoutZoomFactor(),
                     y * window->GetFrame()->LayoutZoomFactor()));
  }
  for (const auto& one : page.scrolled) {
    Node* node = page.nodes->at(one.id).Get();
    if (!node->GetDocument().GetFrame())
      continue;
    const double zoom = node->GetDocument().GetFrame()->LayoutZoomFactor();
    places->nodes.push_back(node);
    places->at.push_back(ScrollOffset(one.left * zoom, one.top * zoom));
  }
  HoldPlaces(places);
  {
    auto moves = page.moves;
    OpenMoves(moves);
  }
  for (auto& one : page.films)
    page.windows->at(0)
        ->GetTaskRunner(TaskType::kDOMManipulation)
        ->PostTask(
            FROM_HERE,
            BindOnce([](HTMLMediaElement* one) { std::ignore = one->Play(); },
                     WrapPersistent(one.Get())));
  page.films.clear();
  if (bool hid;
      in.ReadBool(&hid) && hid != page.windows->at(0)->document()->hidden())
    for (int r = 0; r < page.realms; ++r)
      if (page.owners[r] != -2)
        page.windows->at(r)
            ->GetTaskRunner(TaskType::kDOMManipulation)
            ->PostTask(FROM_HERE,
                       BindOnce(
                           [](LocalDOMWindow* window) {
                             if (Document* document = window->document())
                               document->DispatchEvent(*Event::CreateBubble(
                                   event_type_names::kVisibilitychange));
                           },
                           WrapPersistent(page.windows->at(r).Get())));
  for (int n = TakeInt(in); n > 0; --n) {
    const int to = TakeInt(in), from = TakeInt(in);
    bool only;
    String where, origin;
    const auto data = in.ReadBytes(TakeInt(in));
    CHECK(data && in.ReadBool(&only) && Take(in, where) && Take(in, origin));
    WhenAwake(blink::BindOnce(
        [](LocalDOMWindow* window, LocalDOMWindow* from,
           scoped_refptr<SerializedScriptValue> data,
           scoped_refptr<const SecurityOrigin> origin,
           scoped_refptr<const SecurityOrigin> only) {
          if (!window->GetFrame())
            return;
          auto* event = MessageEvent::Create(
              Vector<MessagePortChannel>(), std::move(data), origin,
              origin->IsSameOriginWith(window->GetSecurityOrigin())
                  ? MessageEvent::kMessageIsSameOrigin
                  : MessageEvent::kMessageIsCrossOrigin,
              String(), from, nullptr,
              mojom::blink::DelegatedCapability::kNone);
          event->async_task_context()->Schedule(window, "postMessage");
          window->DispatchPostMessage(
              event, std::move(only), CaptureSourceLocation(window),
              window->GetAgent()->cluster_id(), nullptr);
        },
        WrapPersistent(page.windows->at(to).Get()),
        WrapPersistent(page.windows->at(from).Get()),
        SerializedScriptValue::Create(*data),
        SecurityOrigin::CreateFromString(origin),
        only ? SecurityOrigin::CreateFromString(where) : nullptr));
  }

  for (auto& all : page.built)
    for (auto& one : *all)
      if (one &&
          std::string_view(ToWrapperTypeInfo(one.Get())->interface_name) ==
              "WebSocket" &&
          DroppedSockets().erase(static_cast<DOMWebSocket*>(one.Get()))) {
        auto* socket = static_cast<DOMWebSocket*>(one.Get());
        socket->GetExecutionContext()
            ->GetTaskRunner(TaskType::kWebSocket)
            ->PostTask(FROM_HERE, BindOnce(
                                      [](DOMWebSocket* one) {
                                        one->DispatchEvent(*Event::Create(
                                            event_type_names::kError));
                                        one->DispatchEvent(
                                            *MakeGarbageCollected<CloseEvent>(
                                                false, 1006, String()));
                                      },
                                      WrapPersistent(socket)));
      }
  for (auto& all : page.built)
    for (auto& one : *all)
      if (one &&
          std::string_view(ToWrapperTypeInfo(one.Get())->interface_name) ==
              "XMLHttpRequest" &&
          DroppedSockets().erase(static_cast<XMLHttpRequest*>(one.Get()))) {
        auto* request = static_cast<XMLHttpRequest*>(one.Get());
        request->GetExecutionContext()
            ->GetTaskRunner(TaskType::kNetworking)
            ->PostTask(FROM_HERE,
                       BindOnce(
                           [](XMLHttpRequest* one) {
                             one->DispatchEvent(*Event::Create(
                                 event_type_names::kReadystatechange));
                             one->DispatchEvent(*ProgressEvent::Create(
                                 event_type_names::kError, false, 0, 0));
                             one->DispatchEvent(*ProgressEvent::Create(
                                 event_type_names::kLoadend, false, 0, 0));
                           },
                           WrapPersistent(request)));
      }

  page.finished = true;
  g_awake = base::TimeTicks::Now();
  if (!Later().empty())
    page.windows->at(0)
        ->GetTaskRunner(TaskType::kInternalDefault)
        ->PostTask(FROM_HERE, BindOnce(&Awake));
  page.windows->at(0)
      ->GetTaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(FROM_HERE, BindOnce(&LetGo), base::Seconds(2));

  Woken(page.waiting.empty() && !g_broken);
}

bool TakeAddress(const void* frame, std::string* address) {
  const auto at = LoadThis().find(frame);
  if (at == LoadThis().end())
    return false;
  *address = std::move(at->second);
  LoadThis().erase(at);
  return true;
}

void StartRests() {
  MessagePortDescriptor::SetInstrumentationDelegate(&Ends::Get());
}

void AwaitEnd(LocalDOMWindow* window, int waited) {
  if (!window || !window->GetFrame())
    return Finish({});
  const bool ended = window->document()->LoadEventFinished();
  if (!ended && waited >= 20) {
    return Finish({});
  }
  if (ended)
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostTask(FROM_HERE, BindOnce(&KeepPage, WrapPersistent(window)));
  else
    window->GetTaskRunner(TaskType::kInternalDefault)
        ->PostDelayedTask(
            FROM_HERE, BindOnce(&AwaitEnd, WrapPersistent(window), waited + 1),
            base::Milliseconds(25));
}

void RestPage(WebLocalFrame* frame,
              base::OnceCallback<void(std::string, bool)> done) {
  LocalFrame* its = frame ? To<WebLocalFrameImpl>(frame)->GetFrame() : nullptr;

  if (!its || !its->IsMainFrame() || Wanting())
    return std::move(done).Run({}, false);
  Wanting() = std::move(done);
  g_asked = base::TimeTicks::Now();
  LocalDOMWindow* window = its->DomWindow();

  for (Frame* one = its; one; one = one->Tree().TraverseNext(its))
    if (auto* local = DynamicTo<LocalFrame>(one))
      local->Loader().StopAllLoaders(true);
  AwaitEnd(window, 0);
}

bool HoldsDrawing(LocalDOMWindow* window) {
  return g_undressed && IsMainThread() && Saved().windows &&
         Saved().windows->Contains(window);
}
void SeeInserted(Node& root) {
  if (!IsMainThread() || !DOMWrapperWorld::NonMainWorldsExistInMainThread())
    return;
  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate || !isolate->InContext())
    return;
  v8::HandleScope scope(isolate);
  ScriptState* state =
      ScriptState::MaybeFrom(isolate, isolate->GetCurrentContext());
  if (state && state->World().IsIsolatedWorld())
    Guests().insert(&root);
  else if (!Guests().empty())
    Guests().erase(&root);
}
void Scrolled(Node* node) {
  if (node && !g_placing && IsMainThread() && Saved().finished &&
      base::TimeTicks::Now() - g_awake < base::Seconds(5))
    Moved().insert(node);
}
void KeepAddress(ExecutionContext* of, const String& url, Blob* blob) {
  if (!IsMainThread()) {
    AddressesHere().insert(url.Utf8());
    return;
  }
  auto& all = Addresses();
  auto at = all.find(of);
  AddressMap* mine = at == all.end() ? nullptr : at->value.Get();
  if (!mine) {
    mine = MakeGarbageCollected<AddressMap>();
    all.Set(of, mine);
  }
  mine->Set(url, blob);
}
void DropAddress(ExecutionContext* of, const String& url) {
  if (!IsMainThread()) {
    if (url.IsNull())
      AddressesHere().clear();
    else
      AddressesHere().erase(url.Utf8());
    return;
  }
  auto at = Addresses().find(of);
  if (at == Addresses().end())
    return;
  if (url.IsNull())
    Addresses().erase(at);
  else
    at->value->erase(url);
}
void KeepCacheName(int64_t id, const String& name) {
  if (IsMainThread())
    CachesAsked()[id] = name;
}
void KeepCache(int64_t id, Cache* cache) {
  if (IsMainThread())
    if (auto node = CachesAsked().extract(id); !node.empty())
      CacheNames().Set(cache, node.mapped());
}
void KeepFont(FontFace* font,
              const String& source,
              base::span<const uint8_t> data) {
  if (!IsMainThread())
    return;
  auto* one = MakeGarbageCollected<FontOf>();
  one->source = source;
  one->lost = data.size() > kLargestFont;
  if (!one->lost)
    one->bytes = std::string(base::as_string_view(data));
  FontSources().Set(font, one);
}

void KeepFeed(SourceBuffer* to,
              int kind,
              double offset,
              double from,
              double until,
              int mode,
              base::span<const uint8_t> data,
              const String& type) {
  if (!IsMainThread())
    return;
  if (kind == 4) {
    auto* feed = MakeGarbageCollected<Feed>();
    feed->type = type.IsNull() ? g_empty_string : type;
    Feeds().Set(to, feed);
    return;
  }
  auto at = Feeds().find(to);
  if (at == Feeds().end() || at->value->lost)
    return;
  Feed* feed = at->value;
  size_t all = data.size();
  for (auto& one : Feeds())
    all += one.value->size;
  if (all > kFilm) {
    feed->lost = true;
    feed->steps = {};
    feed->size = 0;
    return;
  }
  feed->size += data.size();
  feed->steps.push_back({kind, offset, from, until, mode,
                         std::string(base::as_string_view(data)), type});
}

bool Hushes(Node* node, const Event& event) {
  LocalDOMWindow* window = node->GetDocument().domWindow();
  if (window && IsWaking(window))
    return true;
  auto& all = Hushed();
  if (all.empty() || !event.isTrusted())
    return false;
  auto at = all.find(node);
  if (at == all.end())
    return false;
  HushOf* one = at->value;
  const AtomicString& type = event.type();
  if (auto* media = DynamicTo<HTMLMediaElement>(node)) {
    static const base::NoDestructor<std::set<std::string>> again(
        {"loadstart", "progress", "suspend", "emptied", "durationchange",
         "loadedmetadata", "loadeddata", "canplay", "canplaythrough", "seeking",
         "seeked", "timeupdate", "volumechange", "ratechange", "resize",
         "waiting"});
    const bool begins =
        type == event_type_names::kPlay || type == event_type_names::kPlaying;
    const auto now = base::TimeTicks::Now();
    if (type == event_type_names::kError && one->dead) {
      all.erase(at);
      return true;
    }
    if (type == event_type_names::kError ||
        now - one->since > base::Seconds(10)) {
      all.erase(at);
      return false;
    }
    const bool set = type == event_type_names::kVolumechange ||
                     type == event_type_names::kRatechange;
    if (set && !StillWaking() && now - g_awake > base::Milliseconds(500))
      return false;
    if ((begins && !one->plays) ||
        (type == event_type_names::kPause && !StillWaking())) {
      all.erase(at);
      return false;
    }
    return again->contains(type.Utf8()) || begins;
  }
  if (type != event_type_names::kLoad && type != event_type_names::kError)
    return false;
  auto* image = DynamicTo<HTMLImageElement>(node);
  const bool same = !image || image->currentSrc() == one->src;
  all.erase(at);
  return same;
}

bool WasGiven() {
  return base::CommandLine::ForCurrentProcess()->HasSwitch(kRest);
}
bool CanWake() {
  return WasGiven() && !Given().empty();
}
void WhenWoken(base::OnceCallback<void(bool)> done) {
  if (g_woken)
    return std::move(done).Run(*g_woken);
  Awaiting() = std::move(done);
}

}
