# loka_compile_pin(<name> REFUSES <tu> ACCEPTS <tu>)
function(loka_compile_pin NAME)
  cmake_parse_arguments(PIN "" "REFUSES;ACCEPTS" "" ${ARGN})
  if(NOT PIN_REFUSES OR NOT PIN_ACCEPTS OR PIN_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "loka_compile_pin requires REFUSES <tu> ACCEPTS <tu>")
  endif()

  add_library(compilePin_${NAME}_refuses OBJECT EXCLUDE_FROM_ALL ${PIN_REFUSES})
  add_library(compilePin_${NAME}_accepts OBJECT ${PIN_ACCEPTS})
  foreach(kind IN ITEMS refuses accepts)
    set(target compilePin_${NAME}_${kind})
    target_link_libraries(${target} PRIVATE LokaContractTestEnvironment)
    loka_enable_warnings(${target})
    set_target_properties(${target} PROPERTIES
      CXX_STANDARD 98
      CXX_STANDARD_REQUIRED YES
    )
  endforeach()

  if(LOKA_COMPILE_PINS)
    add_test(NAME compileRefuses-${NAME}
      COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
        --config $<CONFIG> --target compilePin_${NAME}_refuses)
    set_tests_properties(compileRefuses-${NAME} PROPERTIES
      WILL_FAIL TRUE RESOURCE_LOCK loka-build-dir)
  endif()
  add_test(NAME compileAccepts-${NAME}
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
      --config $<CONFIG> --target compilePin_${NAME}_accepts)
  set_tests_properties(compileAccepts-${NAME} PROPERTIES
    RESOURCE_LOCK loka-build-dir)
endfunction()

loka_compile_pin(borrowed-state-is-read-only
  REFUSES pins/refuses_set_on_borrowed_state.cpp
  ACCEPTS pins/accepts_get_on_borrowed_state.cpp
)

loka_compile_pin(bindings-need-the-token
  REFUSES pins/refuses_bindings_need_the_token.cpp
  ACCEPTS pins/accepts_bindings_need_the_token.cpp
)

loka_compile_pin(seat-runtime-read-is-a-copy
  REFUSES pins/refuses_seat_runtime_read.cpp
  ACCEPTS pins/accepts_seat_runtime_read.cpp
)

loka_compile_pin(keyed-declarer-is-a-member-of-the-boundary
  REFUSES pins/refuses_keyed_declarer_member.cpp
  ACCEPTS pins/accepts_keyed_declarer_member.cpp
)

loka_compile_pin(keyed-declarer-owner-is-a-boundary
  REFUSES pins/refuses_keyed_declarer_not_a_boundary.cpp
  ACCEPTS pins/accepts_keyed_declarer_member.cpp
)

loka_compile_pin(observablelist-copy
  REFUSES pins/refuses_observablelist_copy.cpp
  ACCEPTS pins/accepts_observablelist_copy.cpp
)

loka_compile_pin(observablelist-assign
  REFUSES pins/refuses_observablelist_assign.cpp
  ACCEPTS pins/accepts_observablelist_assign.cpp
)

loka_compile_pin(observablelist-entry-size
  REFUSES pins/refuses_observablelist_entry_size.cpp
  ACCEPTS pins/accepts_observablelist_entry_size.cpp
)

loka_compile_pin(mirroredlist-copy
  REFUSES pins/refuses_mirroredlist_copy.cpp
  ACCEPTS pins/accepts_mirroredlist_copy.cpp
)

loka_compile_pin(mirroredlist-assign
  REFUSES pins/refuses_mirroredlist_assign.cpp
  ACCEPTS pins/accepts_mirroredlist_assign.cpp
)

loka_compile_pin(lazyscope-requires-owning-node
  REFUSES pins/refuses_lazyscope_component.cpp
  ACCEPTS pins/accepts_lazyscope_owner.cpp
)

loka_compile_pin(lazyflex-requires-component-props
  REFUSES pins/refuses_lazyflex_component_props.cpp
  ACCEPTS pins/accepts_lazyflex_component_props.cpp
)

loka_compile_pin(tracker-copy
  REFUSES pins/refuses_tracker_copy.cpp
  ACCEPTS pins/accepts_tracker_construction.cpp
)

loka_compile_pin(tracker-assign
  REFUSES pins/refuses_tracker_assign.cpp
  ACCEPTS pins/accepts_tracker_construction.cpp
)

loka_compile_pin(nestable-definition-copy
  REFUSES pins/refuses_nestable_definition_copy.cpp
  ACCEPTS pins/accepts_nestable_definition_construction.cpp
)

loka_compile_pin(nestable-definition-assign
  REFUSES pins/refuses_nestable_definition_assign.cpp
  ACCEPTS pins/accepts_nestable_definition_construction.cpp
)

loka_compile_pin(small-object-pool-source-alignment
  REFUSES pins/refuses_small_object_pool_unaligned_source.cpp
  ACCEPTS pins/accepts_small_object_pool_aligned_source.cpp
)

loka_compile_pin(branch-seat-registration-plan-copy
  REFUSES pins/refuses_branch-seat-registration-plan-copy.cpp
  ACCEPTS pins/accepts_branch-seat-registration-plan-copy.cpp
)

loka_compile_pin(scene-set-window
  REFUSES pins/refuses_scene-set-window.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-manager-set-window
  REFUSES pins/refuses_scene-manager-set-window.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-detach-is-seat-owned
  REFUSES pins/refuses_scene_detach.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-attach-is-seat-owned
  REFUSES pins/refuses_scene_attach.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-unmount-is-seat-owned
  REFUSES pins/refuses_scene_unmount.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-lifecycle-is-seat-owned
  REFUSES pins/refuses_scene_lifecycle.cpp
  ACCEPTS pins/accepts_scene_requests.cpp
)

loka_compile_pin(scene-teardown-is-window-owned
  REFUSES pins/refuses_window_scene_teardown.cpp
  ACCEPTS pins/accepts_external_window_scene_teardown.cpp
)

loka_compile_pin(open-file-dialog-props-requires-node-state
  REFUSES pins/refuses_open_file_dialog_props_raw_state.cpp
  ACCEPTS pins/accepts_open_file_dialog_node_state.cpp
)

loka_compile_pin(open-file-dialog-definition-requires-node-state
  REFUSES pins/refuses_open_file_dialog_definition_raw_state.cpp
  ACCEPTS pins/accepts_open_file_dialog_node_state.cpp
)

loka_compile_pin(edittext-requires-write-seat
  REFUSES pins/refuses_edittext_raw_mutable_state.cpp
  ACCEPTS pins/accepts_edittext_write_seat.cpp
)

loka_compile_pin(seat-descriptor-non-node
  REFUSES pins/refuses_seat_non_node.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-private-node
  REFUSES pins/refuses_seat_private_node.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-ambiguous-node
  REFUSES pins/refuses_seat_ambiguous_node.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-incomplete-node
  REFUSES pins/refuses_seat_incomplete_node.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-zero
  REFUSES pins/refuses_seat_zero.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-negative
  REFUSES pins/refuses_seat_negative.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-unterminated
  REFUSES pins/refuses_seat_unterminated.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-missing
  REFUSES pins/refuses_seat_missing.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-missing-direct
  REFUSES pins/refuses_seat_missing_direct.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-descriptor-wrong-wrapper
  REFUSES pins/refuses_seat_wrong_wrapper.cpp
  ACCEPTS pins/accepts_seat_descriptor.cpp
)

loka_compile_pin(seat-ticket-copy
  REFUSES pins/refuses_seat_ticket_copy.cpp
  ACCEPTS pins/accepts_seat_ticket_borrow.cpp
)

loka_compile_pin(derived-node-state-is-read-only
  REFUSES pins/refuses_derived_node_state_set.cpp
  ACCEPTS pins/accepts_derived_node_state_read.cpp
)

loka_compile_pin(derived-node-needs-mutable-input
  REFUSES pins/refuses_derived_node_derived_dependency.cpp
  ACCEPTS pins/accepts_derived_node_mutable_dependency.cpp
)

loka_compile_pin(style-size-vocabulary-is-closed
  REFUSES pins/refuses_style_size_11.cpp
  ACCEPTS pins/accepts_style_size_12.cpp
)

loka_compile_pin(text-style-only-applies-to-text
  REFUSES pins/refuses_canvas_text_style.cpp
  ACCEPTS pins/accepts_text_text_style.cpp
)

loka_compile_pin(style-families-do-not-cross-merge
  REFUSES pins/refuses_cross_family_style_merge.cpp
  ACCEPTS pins/accepts_same_family_style_merge.cpp
)

loka_compile_pin(attributed-block-style
  REFUSES pins/refuses_attributed_block_style.cpp
  ACCEPTS pins/accepts_attributed_block_style.cpp
)

loka_compile_pin(attributed-string-conversion
  REFUSES pins/refuses_attributed_string_conversion.cpp
  ACCEPTS pins/accepts_attributed_string_conversion.cpp
)

loka_compile_pin(reported-set
  REFUSES pins/refuses_reported_set.cpp
  ACCEPTS pins/accepts_reported_set.cpp
)

loka_compile_pin(editor-fact-seat
  REFUSES pins/refuses_editor_fact_seat.cpp
  ACCEPTS pins/accepts_editor_fact_seat.cpp
)

loka_compile_pin(editor-document-construction
  REFUSES pins/refuses_editor_document_construction.cpp
  ACCEPTS pins/accepts_editor_document_construction.cpp
)

loka_compile_pin(editor-document-access
  REFUSES pins/refuses_editor_document_access.cpp
  ACCEPTS pins/accepts_editor_document_access.cpp
)

loka_compile_pin(editor-old-cursor-constructor
  REFUSES pins/refuses_editor_old_cursor_constructor.cpp
  ACCEPTS pins/accepts_editor_old_cursor_constructor.cpp
)

loka_compile_pin(reported-mutable-alias
  REFUSES pins/refuses_reported_mutable_alias.cpp
  ACCEPTS pins/accepts_reported_mutable_alias.cpp
)

loka_compile_pin(reported-props-door
  REFUSES pins/refuses_reported_props_door.cpp
  ACCEPTS pins/accepts_reported_props_door.cpp
)

loka_compile_pin(request-reply-read-only
  REFUSES pins/refuses_request-reply-read-only.cpp
  ACCEPTS pins/accepts_request-reply-read-only.cpp
)

loka_compile_pin(request-no-node-state
  REFUSES pins/refuses_request-no-node-state.cpp
  ACCEPTS pins/accepts_request-no-node-state.cpp
)

loka_compile_pin(editor-requires-request
  REFUSES pins/refuses_editor-requires-request.cpp
  ACCEPTS pins/accepts_editor-requires-request.cpp
)


loka_compile_pin(editor-seam-key
  REFUSES pins/refuses_editor_seam_key.cpp
  ACCEPTS pins/accepts_editor_seam_key.cpp
)

loka_compile_pin(editor-wrong-seam-key
  REFUSES pins/refuses_editor_wrong_seam_key.cpp
  ACCEPTS pins/accepts_editor_wrong_seam_key.cpp
)

loka_compile_pin(editor-context-friend
  REFUSES pins/refuses_editor_context_friend.cpp
  ACCEPTS pins/accepts_editor_context_friend.cpp
)

loka_compile_pin(handler-wrong-seam-key
  REFUSES pins/refuses_handler_wrong_seam_key.cpp
  ACCEPTS pins/accepts_handler_wrong_seam_key.cpp
)

loka_compile_pin(request-wall-direct-command
  REFUSES pins/refuses_request-wall-direct-command.cpp
  ACCEPTS pins/accepts_request-wall-direct-command.cpp
)

loka_compile_pin(request-wall-direct-command-reply
  REFUSES pins/refuses_request-wall-direct-command-reply.cpp
  ACCEPTS pins/accepts_request-wall-direct-command-reply.cpp
)

loka_compile_pin(request-wall-direct-untyped
  REFUSES pins/refuses_request-wall-direct-untyped.cpp
  ACCEPTS pins/accepts_request-wall-direct-untyped.cpp
)

loka_compile_pin(request-wall-direct-untyped-reply
  REFUSES pins/refuses_request-wall-direct-untyped-reply.cpp
  ACCEPTS pins/accepts_request-wall-direct-untyped-reply.cpp
)

loka_compile_pin(request-wall-batch-command
  REFUSES pins/refuses_request-wall-batch-command.cpp
  ACCEPTS pins/accepts_request-wall-batch-command.cpp
)

loka_compile_pin(request-wall-batch-command-reply
  REFUSES pins/refuses_request-wall-batch-command-reply.cpp
  ACCEPTS pins/accepts_request-wall-batch-command-reply.cpp
)

loka_compile_pin(request-wall-batch-untyped
  REFUSES pins/refuses_request-wall-batch-untyped.cpp
  ACCEPTS pins/accepts_request-wall-batch-untyped.cpp
)

loka_compile_pin(request-wall-batch-untyped-reply
  REFUSES pins/refuses_request-wall-batch-untyped-reply.cpp
  ACCEPTS pins/accepts_request-wall-batch-untyped-reply.cpp
)

loka_compile_pin(request-wall-immediate-command
  REFUSES pins/refuses_request-wall-immediate-command.cpp
  ACCEPTS pins/accepts_request-wall-immediate-command.cpp
)

loka_compile_pin(request-wall-immediate-command-reply
  REFUSES pins/refuses_request-wall-immediate-command-reply.cpp
  ACCEPTS pins/accepts_request-wall-immediate-command-reply.cpp
)

loka_compile_pin(request-wall-immediate-untyped
  REFUSES pins/refuses_request-wall-immediate-untyped.cpp
  ACCEPTS pins/accepts_request-wall-immediate-untyped.cpp
)

loka_compile_pin(request-wall-immediate-untyped-reply
  REFUSES pins/refuses_request-wall-immediate-untyped-reply.cpp
  ACCEPTS pins/accepts_request-wall-immediate-untyped-reply.cpp
)

loka_compile_pin(request-binding-sourceless-command
  REFUSES pins/refuses_request-binding-sourceless-command.cpp
  ACCEPTS pins/accepts_request-binding-sourceless-command.cpp
)

loka_compile_pin(request-wall-direct-editor-command
  REFUSES pins/refuses_request-wall-direct-editor-command.cpp
  ACCEPTS pins/accepts_request-wall-direct-editor-command.cpp
)

loka_compile_pin(request-wall-batch-editor-command
  REFUSES pins/refuses_request-wall-batch-editor-command.cpp
  ACCEPTS pins/accepts_request-wall-batch-editor-command.cpp
)

loka_compile_pin(request-wall-immediate-editor-command
  REFUSES pins/refuses_request-wall-immediate-editor-command.cpp
  ACCEPTS pins/accepts_request-wall-immediate-editor-command.cpp
)

loka_compile_pin(request-binding-sourceless-editor-command
  REFUSES pins/refuses_request-binding-sourceless-editor-command.cpp
  ACCEPTS pins/accepts_request-binding-sourceless-editor-command.cpp
)

loka_compile_pin(focus-string
  REFUSES pins/refuses_focus-string.cpp
  ACCEPTS pins/accepts_focus-string.cpp
)

loka_compile_pin(focus-unregistered
  REFUSES pins/refuses_focus-unregistered.cpp
  ACCEPTS pins/accepts_focus-unregistered.cpp
)

loka_compile_pin(focus-window-entry
  REFUSES pins/refuses_focus-window-entry.cpp
  ACCEPTS pins/accepts_focus-window-entry.cpp
)

loka_compile_pin(defer-needs-the-key
  REFUSES pins/refuses_defer_without_key.cpp
  ACCEPTS pins/accepts_defer_testing_door.cpp
)

loka_compile_pin(defer-key-is-private
  REFUSES pins/refuses_defer_key_construction.cpp
  ACCEPTS pins/accepts_defer_testing_door.cpp
)

loka_compile_pin(text-align-enum
  REFUSES pins/refuses_text_align.cpp
  ACCEPTS pins/accepts_text_align.cpp
)

loka_compile_pin(flowslot-needs-owner
  REFUSES pins/refuses_flowslot_default.cpp
  ACCEPTS pins/accepts_flowslot_owner.cpp
)

loka_compile_pin(flowslot-testing-key-is-private
  REFUSES pins/refuses_flowslot_key.cpp
  ACCEPTS pins/accepts_flowslot_testing.cpp
)

loka_compile_pin(focus-post-unregistered
  REFUSES pins/refuses_focus-post.cpp
  ACCEPTS pins/accepts_focus-post.cpp
)

loka_compile_pin(observed-use-copy
  REFUSES pins/refuses_observed_use_copy.cpp
  ACCEPTS pins/accepts_observed_use_borrow.cpp
)

loka_compile_pin(borrow-scope-copy
  REFUSES pins/refuses_borrow-scope-copy.cpp
  ACCEPTS pins/accepts_borrow-scope-copy.cpp
)

loka_compile_pin(borrow-phase-copy
  REFUSES pins/refuses_borrow-phase-copy.cpp
  ACCEPTS pins/accepts_borrow-phase-copy.cpp
)

loka_compile_pin(borrow-controller-copy
  REFUSES pins/refuses_borrow-controller-copy.cpp
  ACCEPTS pins/accepts_borrow-controller-copy.cpp
)

loka_compile_pin(settle-single-owner
  REFUSES pins/refuses_settle-single-owner.cpp
  ACCEPTS pins/accepts_settle-single-owner.cpp
)

loka_compile_pin(settle-multi-owner
  REFUSES pins/refuses_settle-multi-owner.cpp
  ACCEPTS pins/accepts_settle-multi-owner.cpp
)

loka_compile_pin(borrow-owner-construction
  REFUSES pins/refuses_borrow-owner-construction.cpp
  ACCEPTS pins/accepts_borrow-owner-construction.cpp
)

loka_compile_pin(borrow-owner-default
  REFUSES pins/refuses_borrow-owner-default.cpp
  ACCEPTS pins/accepts_borrow-owner-default.cpp
)

loka_compile_pin(borrow-owner-copy
  REFUSES pins/refuses_borrow-owner-copy.cpp
  ACCEPTS pins/accepts_borrow-owner-copy.cpp
)

loka_compile_pin(null-input-body
  REFUSES pins/refuses_null_input_body.cpp
  ACCEPTS pins/accepts_null_input_body.cpp
)

loka_compile_pin(toolbox-input-body
  REFUSES pins/refuses_toolbox_input_body.cpp
  ACCEPTS pins/accepts_toolbox_input_body.cpp
)
foreach(kind IN ITEMS refuses accepts)
  target_include_directories(compilePin_toolbox-input-body_${kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/tests/toolbox/host ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src)
  target_compile_options(compilePin_toolbox-input-body_${kind} PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
endforeach()

loka_compile_pin(boundary-declaration-is-kernel-owned
  REFUSES pins/refuses_boundary_declaration.cpp
  ACCEPTS pins/accepts_boundary_declaration.cpp
)

loka_compile_pin(paint-source-requires-merge-declaration
  REFUSES pins/refuses_paint_source_declaration.cpp
  ACCEPTS pins/accepts_paint_source_declaration.cpp
)

loka_compile_pin(lazyview-column-requires-recipe
  REFUSES pins/refuses_lazyview_column_recipe.cpp
  ACCEPTS pins/accepts_lazyview_column_recipe.cpp
)

loka_compile_pin(lazyview-row-requires-recipe
  REFUSES pins/refuses_lazyview_row_recipe.cpp
  ACCEPTS pins/accepts_lazyview_row_recipe.cpp
)

loka_compile_pin(lazyview-view-requires-recipe
  REFUSES pins/refuses_lazyview_view_recipe.cpp
  ACCEPTS pins/accepts_lazyview_view_recipe.cpp
)

loka_compile_pin(lazyview-props-requires-recipe
  REFUSES pins/refuses_lazyview_props_recipe.cpp
  ACCEPTS pins/accepts_lazyview_props_recipe.cpp
)

loka_compile_pin(save_file_dialog_result
  REFUSES pins/refuses_save_file_dialog_result.cpp
  ACCEPTS pins/accepts_save_file_dialog_result.cpp)

loka_compile_pin(window_props_menu_bar_retired
  REFUSES pins/refuses_window_props_menu_bar.cpp
  ACCEPTS pins/accepts_window_props_title.cpp
)

loka_compile_pin(spacer-refuses-children
  REFUSES pins/refuses_spacer-refuses-children.cpp
  ACCEPTS pins/accepts_spacer-refuses-children.cpp)

loka_compile_pin(ribbon-control-accepts-only-items
  REFUSES pins/refuses_ribbon-control-accepts-only-items.cpp
  ACCEPTS pins/accepts_ribbon-control-accepts-only-items.cpp
)

loka_compile_pin(ribbon-control-refuses-card
  REFUSES pins/refuses_ribbon-control-card.cpp
  ACCEPTS pins/accepts_ribbon-control-card.cpp
)

loka_compile_pin(ribbon-item-is-not-a-node
  REFUSES pins/refuses_ribbon-item-is-not-a-node.cpp
  ACCEPTS pins/accepts_ribbon-item-is-not-a-node.cpp
)

loka_compile_pin(command-set-slot
  REFUSES pins/refuses_command_set_slot.cpp
  ACCEPTS pins/accepts_command_set_slot.cpp
)

loka_compile_pin(rect-surface-has-no-clear-background
  REFUSES pins/refuses_rect_surface_clear_background.cpp
  ACCEPTS pins/accepts_rect_surface_ground.cpp
)

loka_compile_pin(document_window_seat_requires_facts
  REFUSES pins/refuses_document_window_seat_facts.cpp
  ACCEPTS pins/accepts_document_window_seat_facts.cpp
)

loka_compile_pin(document_window_seat_type_requires_facts
  REFUSES pins/refuses_document_window_seat_type.cpp
  ACCEPTS pins/accepts_document_window_seat_type.cpp
)

loka_compile_pin(dialog_result_cross_payload
  REFUSES pins/refuses_dialog_result_cross_payload.cpp
  ACCEPTS pins/accepts_dialog_result_cross_payload.cpp
)

loka_compile_pin(document_roster_ask_close_private
  REFUSES pins/refuses_document_roster_ask_close.cpp
  ACCEPTS pins/accepts_document_roster_ask_close.cpp
)

loka_compile_pin(show-pointer
  REFUSES pins/refuses_show_pointer.cpp
  ACCEPTS pins/accepts_show_pointer.cpp
)

loka_compile_pin(show-bool
  REFUSES pins/refuses_show_bool.cpp
  ACCEPTS pins/accepts_show_bool.cpp
)

loka_compile_pin(show-temporary
  REFUSES pins/refuses_show_temporary.cpp
  ACCEPTS pins/accepts_show_temporary.cpp
)

loka_compile_pin(show-shift
  REFUSES pins/refuses_show_shift.cpp
  ACCEPTS pins/accepts_show_shift.cpp
)

loka_compile_pin(show-shift-temporary
  REFUSES pins/refuses_show_shift_temporary.cpp
  ACCEPTS pins/accepts_show_shift_temporary.cpp
)

loka_compile_pin(show-conversion
  REFUSES pins/refuses_show_conversion.cpp
  ACCEPTS pins/accepts_show_conversion.cpp
)

loka_compile_pin(show-include-order
  REFUSES pins/refuses_show_include_order.cpp
  ACCEPTS pins/accepts_show_include_order.cpp
)

loka_compile_pin(show-derived
  REFUSES pins/refuses_show_derived.cpp
  ACCEPTS pins/accepts_show_derived.cpp
)

# The host twin exposes the same update/flush boundary without a Classic SDK.
loka_compile_pin(toolbox-update-entry
  REFUSES pins/refuses_toolbox_update_entry.cpp
  ACCEPTS pins/accepts_toolbox_update_entry.cpp
)
foreach(kind IN ITEMS refuses accepts)
  target_include_directories(compilePin_toolbox-update-entry_${kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/tests/toolbox/host ${PROJECT_SOURCE_DIR}/tests ${PROJECT_SOURCE_DIR}/apple/toolbox/src)
  target_compile_definitions(compilePin_toolbox-update-entry_${kind} PRIVATE LOKA_HOST_ZSTACK_UNITS=1)
endforeach()

loka_compile_pin(request-header-neutral
  REFUSES pins/refuses_request-header-neutral.cpp
  ACCEPTS pins/accepts_request-header-neutral.cpp
)

loka_compile_pin(settle-request-reason
  REFUSES pins/refuses_settle-request-reason.cpp
  ACCEPTS pins/accepts_settle-request-reason.cpp
)

loka_compile_pin(request-reasons-distinct
  REFUSES pins/refuses_request-reasons-distinct.cpp
  ACCEPTS pins/accepts_request-reasons-distinct.cpp
)

# Focus deliberately has no Reason; the editor return type is unchanged.
# No meaningful refusing twin exists for this compatibility acceptance pin.
add_library(compilePin_request-focus-and-editor_accepts OBJECT pins/accepts_request-focus-and-editor.cpp)
target_link_libraries(compilePin_request-focus-and-editor_accepts PRIVATE LokaContractTestEnvironment)
loka_enable_warnings(compilePin_request-focus-and-editor_accepts)
set_target_properties(compilePin_request-focus-and-editor_accepts PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
add_test(NAME compileAccepts-request-focus-and-editor
  COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
    --config $<CONFIG> --target compilePin_request-focus-and-editor_accepts)
set_tests_properties(compileAccepts-request-focus-and-editor PROPERTIES RESOURCE_LOCK loka-build-dir)

loka_compile_pin(required-props-default
  REFUSES pins/refuses_required_props_default.cpp
  ACCEPTS pins/accepts_required_props.cpp)

loka_compile_pin(external-clone-shell
  REFUSES pins/refuses_external_shell.cpp
  ACCEPTS pins/accepts_card_clone.cpp)

loka_compile_pin(standalone-nestable
  REFUSES pins/refuses_standalone_nestable.cpp
  ACCEPTS pins/accepts_required_props.cpp)

loka_compile_pin(missing-shell-forwarder
  REFUSES pins/refuses_missing_shell_forwarder.cpp
  ACCEPTS pins/accepts_required_props.cpp)

loka_compile_pin(scrollview-default
  REFUSES pins/refuses_scrollview_default.cpp
  ACCEPTS pins/accepts_scrollview_viewport.cpp)

loka_compile_pin(scrollview-props
  REFUSES pins/refuses_scrollview_props.cpp
  ACCEPTS pins/accepts_scrollview_viewport.cpp)

loka_compile_pin(scrollview-definition
  REFUSES pins/refuses_scrollview_definition.cpp
  ACCEPTS pins/accepts_scrollview_viewport.cpp)

loka_compile_pin(scrollview-setter
  REFUSES pins/refuses_scrollview_setter.cpp
  ACCEPTS pins/accepts_scrollview_viewport.cpp)

loka_compile_pin(scrollview-props-setter
  REFUSES pins/refuses_scrollview_props_setter.cpp
  ACCEPTS pins/accepts_scrollview_viewport.cpp)

loka_compile_pin(scrollview-visit-arity
  REFUSES pins/refuses_scrollview_visit_arity.cpp
  ACCEPTS pins/accepts_scrollview_visit_arity.cpp
)

loka_compile_pin(toolbar-accepts-only-items
  REFUSES pins/refuses_toolbar-accepts-only-items.cpp
  ACCEPTS pins/accepts_toolbar-accepts-only-items.cpp)

loka_compile_pin(toolbar-refuses-card
  REFUSES pins/refuses_toolbar-refuses-card.cpp
  ACCEPTS pins/accepts_toolbar-refuses-card.cpp)

loka_compile_pin(toolbar-refuses-text
  REFUSES pins/refuses_toolbar-refuses-text.cpp
  ACCEPTS pins/accepts_toolbar-refuses-text.cpp)

loka_compile_pin(toolbar-item-is-not-a-node
  REFUSES pins/refuses_toolbar-item-is-not-a-node.cpp
  ACCEPTS pins/accepts_toolbar-item-is-not-a-node.cpp)

loka_compile_pin(toolbar-space-is-not-a-node
  REFUSES pins/refuses_toolbar-space-is-not-a-node.cpp
  ACCEPTS pins/accepts_toolbar-space-is-not-a-node.cpp)

loka_compile_pin(toolbar-label-is-not-a-node
  REFUSES pins/refuses_toolbar-label-is-not-a-node.cpp
  ACCEPTS pins/accepts_toolbar-label-is-not-a-node.cpp)

loka_compile_pin(toolbar-space-has-no-onclick
  REFUSES pins/refuses_toolbar-space-has-no-onclick.cpp
  ACCEPTS pins/accepts_toolbar-space-has-no-onclick.cpp)

loka_compile_pin(toolbar-label-refuses-block-style
  REFUSES pins/refuses_toolbar-label-refuses-block-style.cpp
  ACCEPTS pins/accepts_toolbar-label-refuses-block-style.cpp)

loka_compile_pin(toolbar-label-refuses-block-style-after-title
  REFUSES pins/refuses_toolbar-label-refuses-block-style-after-title.cpp
  ACCEPTS pins/accepts_toolbar-label-refuses-block-style-after-title.cpp)

loka_compile_pin(toolbar-item-refuses-live-title
  REFUSES pins/refuses_toolbar-item-refuses-live-title.cpp
  ACCEPTS pins/accepts_toolbar-item-refuses-live-title.cpp)

loka_compile_pin(toolbar-item-refuses-shown-bool
  REFUSES pins/refuses_toolbar-item-refuses-shown-bool.cpp
  ACCEPTS pins/accepts_toolbar-item-refuses-shown-bool.cpp)

loka_compile_pin(url-opener-zero
  REFUSES pins/refuses_url_opener_zero.cpp
  ACCEPTS pins/accepts_url_opener_zero.cpp
)

loka_compile_pin(url-opener-overflow
  REFUSES pins/refuses_url_opener_overflow.cpp
  ACCEPTS pins/accepts_url_opener_overflow.cpp
)

loka_compile_pin(url-inbox-zero
  REFUSES pins/refuses_url_inbox_zero.cpp
  ACCEPTS pins/accepts_url_inbox_zero.cpp
)

loka_compile_pin(url-inbox-overflow
  REFUSES pins/refuses_url_inbox_overflow.cpp
  ACCEPTS pins/accepts_url_inbox_overflow.cpp
)

loka_compile_pin(text-position-no-construct
  REFUSES pins/refuses_text-position-no-construct.cpp
  ACCEPTS pins/accepts_text-position-no-construct.cpp
)

loka_compile_pin(text-position-no-arithmetic
  REFUSES pins/refuses_text-position-no-arithmetic.cpp
  ACCEPTS pins/accepts_text-position-no-arithmetic.cpp
)

loka_compile_pin(request-text-replacement-no-source
  REFUSES pins/refuses_text_replacement_source.cpp
  ACCEPTS pins/accepts_text_replacement_source.cpp
)

loka_compile_pin(request-text-replacement-private-stage
  REFUSES pins/refuses_text_replacement_stage.cpp
  ACCEPTS pins/accepts_text_replacement_stage.cpp
)

loka_compile_pin(request-text-replacement-reply-write
  REFUSES pins/refuses_text_replacement_reply_write.cpp
  ACCEPTS pins/accepts_text_replacement_reply_write.cpp
)

loka_compile_pin(request-wall-direct-splice
  REFUSES pins/refuses_request-wall-direct-splice.cpp
  ACCEPTS pins/accepts_request-wall-direct-splice.cpp
)

loka_compile_pin(request-wall-direct-splice-reply
  REFUSES pins/refuses_request-wall-direct-splice-reply.cpp
  ACCEPTS pins/accepts_request-wall-direct-splice-reply.cpp
)

foreach(pin IN ITEMS win32-link-press-table win32-attributed-text-input-body)
  loka_compile_pin(${pin}
    REFUSES pins/refuses_${pin}.cpp
    ACCEPTS pins/accepts_${pin}.cpp)
  foreach(kind IN ITEMS refuses accepts)
    target_include_directories(compilePin_${pin}_${kind} PRIVATE
      ${PROJECT_SOURCE_DIR}/tests/win32/host ${PROJECT_SOURCE_DIR}/tests
      ${PROJECT_SOURCE_DIR}/win32/src)
    target_compile_options(compilePin_${pin}_${kind} PRIVATE
      -include ${PROJECT_SOURCE_DIR}/tests/win32/host/Win32TextHost.hpp)
  endforeach()
endforeach()

loka_compile_pin(request-text-splice-private
  REFUSES pins/refuses_text_splice_private.cpp
  ACCEPTS pins/accepts_text_splice_private.cpp
)

loka_compile_pin(request-text-splice-reply-write
  REFUSES pins/refuses_text_splice_reply_write.cpp
  ACCEPTS pins/accepts_text_splice_reply_write.cpp
)

loka_compile_pin(scene-text-documents-visit-private
  REFUSES pins/refuses_scene-text-documents-visit-private.cpp
  ACCEPTS pins/accepts_scene-text-documents-visit-private.cpp
)

loka_compile_pin(scene-text-documents-disconnect-private
  REFUSES pins/refuses_scene-text-documents-disconnect-private.cpp
  ACCEPTS pins/accepts_scene-text-documents-disconnect-private.cpp
)

loka_compile_pin(scene-focus-disconnect-private
  REFUSES pins/refuses_scene-focus-disconnect-private.cpp
  ACCEPTS pins/accepts_scene-focus-disconnect-private.cpp
)

loka_compile_pin(composable-node-participants-private
  REFUSES pins/refuses_composable-node-participants-private.cpp
  ACCEPTS pins/accepts_composable-node-participants-private.cpp
)

loka_compile_pin(composable-node-attach-participants-private
  REFUSES pins/refuses_composable-node-attach-participants-private.cpp
  ACCEPTS pins/accepts_composable-node-attach-participants-private.cpp
)

loka_compile_pin(composable-node-withdraw-participants-private
  REFUSES pins/refuses_composable-node-withdraw-participants-private.cpp
  ACCEPTS pins/accepts_composable-node-withdraw-participants-private.cpp
)

loka_compile_pin(composable-node-reclaim-participants-private
  REFUSES pins/refuses_composable-node-reclaim-participants-private.cpp
  ACCEPTS pins/accepts_composable-node-reclaim-participants-private.cpp
)

# The Toolbox storage contract is checked with the C++98 host QuickDraw types.
loka_compile_pin(toolbox-release-missing
  REFUSES pins/refuses_toolbox_release_missing.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-release-missing_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-release-nonstatic
  REFUSES pins/refuses_toolbox_release_nonstatic.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-release-nonstatic_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-release-signature
  REFUSES pins/refuses_toolbox_release_signature.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-release-signature_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-store-copy
  REFUSES pins/refuses_toolbox_store_copy.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-store-copy_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-store-assign
  REFUSES pins/refuses_toolbox_store_assign.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-store-assign_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-ledger-copy
  REFUSES pins/refuses_toolbox_ledger_copy.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-ledger-copy_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-ledger-assign
  REFUSES pins/refuses_toolbox_ledger_assign.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-ledger-assign_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-chain-copy
  REFUSES pins/refuses_toolbox_chain_copy.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-chain-copy_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()
loka_compile_pin(toolbox-chain-assign
  REFUSES pins/refuses_toolbox_chain_assign.cpp
  ACCEPTS pins/accepts_toolbox_press_rows.cpp)
foreach(_kind refuses accepts)
  target_include_directories(compilePin_toolbox-chain-assign_${_kind} PRIVATE
    ${PROJECT_SOURCE_DIR}/apple/toolbox/src ${PROJECT_SOURCE_DIR}/tests/toolbox/host)
endforeach()

loka_compile_pin(text-view-claim-link
  REFUSES pins/refuses_text-view-claim-link.cpp
  ACCEPTS pins/accepts_text-view-claim-link.cpp
)

loka_compile_pin(text-view-claim-unlink
  REFUSES pins/refuses_text-view-claim-unlink.cpp
  ACCEPTS pins/accepts_text-view-claim-unlink.cpp
)

loka_compile_pin(text-view-claim-refuse
  REFUSES pins/refuses_text-view-claim-refuse.cpp
  ACCEPTS pins/accepts_text-view-claim-refuse.cpp
)

loka_compile_pin(text-view-access-attach
  REFUSES pins/refuses_text-view-access-attach.cpp
  ACCEPTS pins/accepts_text-view-access-attach.cpp
)

loka_compile_pin(text-view-access-detach
  REFUSES pins/refuses_text-view-access-detach.cpp
  ACCEPTS pins/accepts_text-view-access-detach.cpp
)

loka_compile_pin(text-view-access-present
  REFUSES pins/refuses_text-view-access-present.cpp
  ACCEPTS pins/accepts_text-view-access-present.cpp
)

loka_compile_pin(text-view-store-transfer
  REFUSES pins/refuses_text-view-store-transfer.cpp
  ACCEPTS pins/accepts_text-view-store-transfer.cpp
)

loka_compile_pin(text-view-store-attached-view
  REFUSES pins/refuses_text-view-store-attached-view.cpp
  ACCEPTS pins/accepts_text-view-store-attached-view.cpp
)

loka_compile_pin(document-heading-level
  REFUSES pins/refuses_document_heading_level.cpp
  ACCEPTS pins/accepts_document_heading_level.cpp)
loka_compile_pin(document-live-state
  REFUSES pins/refuses_document_live.cpp
  ACCEPTS pins/accepts_document_live.cpp)

add_executable(documentLevelsRelease pins/document_levels_release.cpp)
target_link_libraries(documentLevelsRelease PRIVATE LokaContractTestEnvironment)
target_compile_definitions(documentLevelsRelease PRIVATE NDEBUG)
set_target_properties(documentLevelsRelease PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
loka_enable_warnings(documentLevelsRelease)
add_test(NAME documentLevelsRelease COMMAND documentLevelsRelease)

add_library(documentBoundarySample OBJECT pins/accepts_document.cpp)
target_link_libraries(documentBoundarySample PRIVATE LokaContractTestEnvironment)
set_target_properties(documentBoundarySample PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
loka_enable_warnings(documentBoundarySample)
foreach(target IN ITEMS documentBoundarySample
    compilePin_document-heading-level_accepts compilePin_document-heading-level_refuses
    compilePin_document-live-state_accepts compilePin_document-live-state_refuses)
  if(MSVC)
    target_compile_options(${target} PRIVATE /GR-)
  else()
    target_compile_options(${target} PRIVATE -fno-rtti -fno-exceptions)
  endif()
endforeach()

loka_compile_pin(document-block-reader
  REFUSES pins/refuses_document_block_reader.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(document-rule-reader
  REFUSES pins/refuses_document_rule_reader.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(document-item-rule
  REFUSES pins/refuses_document_item_rule.cpp
  ACCEPTS pins/accepts_document_item_rule.cpp)

loka_compile_pin(document-numbered-list-rule
  REFUSES pins/refuses_document_numbered_list_rule.cpp
  ACCEPTS pins/accepts_document_numbered_list_rule.cpp)

loka_compile_pin(document-image-reader
  REFUSES pins/refuses_document_image_reader.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

# This link probe shares the headless contract binary's configured common library.
# The native test binaries include the header in the SDK-order and contract-test TUs.
if(NOT WIN32 AND NOT APPLE AND NOT LOKA_CLASSIC_MAC)
  add_executable(documentMarkdownLink pins/document_markdown_link.cpp pins/document_markdown_second.cpp)
  target_link_libraries(documentMarkdownLink PRIVATE LokaCommonTesting)
  set_target_properties(documentMarkdownLink PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  loka_enable_warnings(documentMarkdownLink)
  add_test(NAME documentMarkdownLink COMMAND documentMarkdownLink)
endif()

loka_compile_pin(document-numbered-list-item
  REFUSES pins/refuses_document_numbered_list_item.cpp
  ACCEPTS pins/accepts_document_numbered_list_item.cpp)

loka_compile_pin(document-nested-reader
  REFUSES pins/refuses_document_nested_reader.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(document-item-child
  REFUSES pins/refuses_document_item_child.cpp
  ACCEPTS pins/accepts_document_item_child.cpp)

loka_compile_pin(document-item-code
  REFUSES pins/refuses_document_item_code.cpp
  ACCEPTS pins/accepts_document_item_code.cpp)

loka_compile_pin(document-item-later-code
  REFUSES pins/refuses_document_item_later_code.cpp
  ACCEPTS pins/accepts_document_item_later_code.cpp)

loka_compile_pin(document-item-tagged-code
  REFUSES pins/refuses_document_item_tagged_code.cpp
  ACCEPTS pins/accepts_document_item_tagged_code.cpp)

loka_compile_pin(document-nested-child
  REFUSES pins/refuses_document_nested_child.cpp
  ACCEPTS pins/accepts_document_nested_child.cpp)

loka_compile_pin(document-nested-parent
  REFUSES pins/refuses_document_nested_parent.cpp
  ACCEPTS pins/accepts_document_nested_parent.cpp)

loka_compile_pin(document-direct-list
  REFUSES pins/refuses_document_direct_list.cpp
  ACCEPTS pins/accepts_document_direct_list.cpp)
loka_compile_pin(document-tagged-direct-list
  REFUSES pins/refuses_document_tagged_direct_list.cpp
  ACCEPTS pins/accepts_document_tagged_direct_list.cpp)

loka_compile_pin(document-nested-parentheses
  REFUSES pins/refuses_document_nested_parentheses.cpp
  ACCEPTS pins/accepts_document_nested_parentheses.cpp)

loka_compile_pin(document-table-bare
  REFUSES pins/refuses_document_table_bare.cpp
  ACCEPTS pins/accepts_document_table_bare.cpp)

loka_compile_pin(document-table-bare-mark
  REFUSES pins/refuses_document_table_bare_mark.cpp
  ACCEPTS pins/accepts_document_table_bare_mark.cpp)

loka_compile_pin(document-table-mark-only
  REFUSES pins/refuses_document_table_mark_only.cpp
  ACCEPTS pins/accepts_document_table_mark_only.cpp)

loka_compile_pin(document-table-empty-first
  REFUSES pins/refuses_document_table_empty_first.cpp
  ACCEPTS pins/accepts_document_table_empty_first.cpp)

loka_compile_pin(document-table-empty-middle
  REFUSES pins/refuses_document_table_empty_middle.cpp
  ACCEPTS pins/accepts_document_table_empty_middle.cpp)

loka_compile_pin(document-table-empty-last
  REFUSES pins/refuses_document_table_empty_last.cpp
  ACCEPTS pins/accepts_document_table_empty_last.cpp)

loka_compile_pin(document-table-ninth
  REFUSES pins/refuses_document_table_ninth.cpp
  ACCEPTS pins/accepts_document_table_ninth.cpp)

loka_compile_pin(document-table-short-middle
  REFUSES pins/refuses_document_table_short_middle.cpp
  ACCEPTS pins/accepts_document_table_short_middle.cpp)

loka_compile_pin(document-table-long-middle
  REFUSES pins/refuses_document_table_long_middle.cpp
  ACCEPTS pins/accepts_document_table_long_middle.cpp)

loka_compile_pin(document-table-short-last
  REFUSES pins/refuses_document_table_short_last.cpp
  ACCEPTS pins/accepts_document_table_short_last.cpp)

loka_compile_pin(document-table-long-last
  REFUSES pins/refuses_document_table_long_last.cpp
  ACCEPTS pins/accepts_document_table_long_last.cpp)

loka_compile_pin(document-table-parentheses
  REFUSES pins/refuses_document_table_parentheses.cpp
  ACCEPTS pins/accepts_document_table_parentheses.cpp)

loka_compile_pin(document-table-early-placement
  REFUSES pins/refuses_document_table_early_placement.cpp
  ACCEPTS pins/accepts_document_table_early_placement.cpp)

loka_compile_pin(document-table-paragraph
  REFUSES pins/refuses_document_table_paragraph.cpp
  ACCEPTS pins/accepts_document_table_paragraph.cpp)

loka_compile_pin(document-table-list
  REFUSES pins/refuses_document_table_list.cpp
  ACCEPTS pins/accepts_document_table_list.cpp)

loka_compile_pin(document-table-integer
  REFUSES pins/refuses_document_table_integer.cpp
  ACCEPTS pins/accepts_document_table_integer.cpp)

loka_compile_pin(document-table-zero
  REFUSES pins/refuses_document_table_zero.cpp
  ACCEPTS pins/accepts_document_table_zero.cpp)

loka_compile_pin(document-table-null
  REFUSES pins/refuses_document_table_null.cpp
  ACCEPTS pins/accepts_document_table_null.cpp)

loka_compile_pin(document-table-pointer
  REFUSES pins/refuses_document_table_pointer.cpp
  ACCEPTS pins/accepts_document_table_pointer.cpp)

loka_compile_pin(document-table-early-tag
  REFUSES pins/refuses_document_table_early_tag.cpp
  ACCEPTS pins/accepts_document_table_early_tag.cpp)

loka_compile_pin(document-table-short-tag
  REFUSES pins/refuses_document_table_short_tag.cpp
  ACCEPTS pins/accepts_document_table_short_tag.cpp)

loka_compile_pin(document-table-old-row
  REFUSES pins/refuses_document_table_old_row.cpp
  ACCEPTS pins/accepts_document_table_old_row.cpp)

loka_compile_pin(document-table-list-first
  REFUSES pins/refuses_document_table_list_first.cpp
  ACCEPTS pins/accepts_document_table_list_first.cpp)

loka_compile_pin(document-table-table-first
  REFUSES pins/refuses_document_table_table_first.cpp
  ACCEPTS pins/accepts_document_table_table_first.cpp)

loka_compile_pin(document-table-reader-enter
  REFUSES pins/refuses_document_table_reader_enter.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(document-table-reader-leave
  REFUSES pins/refuses_document_table_reader_leave.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(document-table-reader-read
  REFUSES pins/refuses_document_table_reader_read.cpp
  ACCEPTS pins/accepts_document_block_reader.cpp)

loka_compile_pin(image-view-file-image
  REFUSES pins/refuses_image_view_file_image.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-attr-file-image
  REFUSES pins/refuses_image_view_attr_file_image.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-file-modifiers-image
  REFUSES pins/refuses_image_view_file_modifiers_image.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-file-double-attr
  REFUSES pins/refuses_image_view_file_double_attr.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-attr-file-attr
  REFUSES pins/refuses_image_view_attr_file_attr.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-image-double-attr
  REFUSES pins/refuses_image_view_image_double_attr.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(image-view-double-file
  REFUSES pins/refuses_image_view_double_file.cpp
  ACCEPTS pins/accepts_image_view_chains.cpp)

loka_compile_pin(lazylist-missing
  REFUSES pins/refuses_lazylist_missing.cpp
  ACCEPTS pins/accepts_lazylist_missing_fixed.cpp)

loka_compile_pin(lazylist-signature
  REFUSES pins/refuses_lazylist_signature.cpp
  ACCEPTS pins/accepts_lazylist_signature_fixed.cpp)

loka_compile_pin(lazylist-wrap
  REFUSES pins/refuses_lazylist_wrap.cpp
  ACCEPTS pins/accepts_lazylist_wrap.cpp)

loka_compile_pin(lazylist-cells
  REFUSES pins/refuses_lazylist_cells.cpp
  ACCEPTS pins/accepts_lazylist_cells.cpp)

loka_compile_pin(lazylist-component
  REFUSES pins/refuses_lazylist_component.cpp
  ACCEPTS pins/accepts_lazylist_wrap.cpp)

loka_compile_pin(lazylist-handler-owned-pass
  REFUSES pins/refuses_lazylist_saved_pass.cpp
  ACCEPTS pins/accepts_lazylist_missing_fixed.cpp)

loka_compile_pin(lazymatch-kind-missing
  REFUSES pins/refuses_lazymatch_kind_missing.cpp
  ACCEPTS pins/accepts_lazymatch_kind_missing.cpp)

loka_compile_pin(lazymatch-kind-const
  REFUSES pins/refuses_lazymatch_kind_const.cpp
  ACCEPTS pins/accepts_lazymatch_kind_const.cpp)

loka_compile_pin(lazymatch-kind-value
  REFUSES pins/refuses_lazymatch_kind_value.cpp
  ACCEPTS pins/accepts_lazymatch_kind_value.cpp)

loka_compile_pin(lazymatch-kind-void
  REFUSES pins/refuses_lazymatch_kind_void.cpp
  ACCEPTS pins/accepts_lazymatch_kind_void.cpp)

loka_compile_pin(lazymatch-kind-order
  REFUSES pins/refuses_lazymatch_kind_order.cpp
  ACCEPTS pins/accepts_lazymatch_kind_order.cpp)

loka_compile_pin(lazymatch-kind-member-otherwise
  REFUSES pins/refuses_lazymatch_kind_member_otherwise.cpp
  ACCEPTS pins/accepts_lazymatch_kind_member_otherwise.cpp)

loka_compile_pin(lazymatch-kind-member-case
  REFUSES pins/refuses_lazymatch_kind_member_case.cpp
  ACCEPTS pins/accepts_lazymatch_kind_member_case.cpp)

loka_compile_pin(lazymatch-kind-safe-bool-case
  REFUSES pins/refuses_lazymatch_kind_safe_bool_case.cpp
  ACCEPTS pins/accepts_lazymatch_kind_safe_bool_case.cpp)

loka_compile_pin(lazymatch-kind-assign
  REFUSES pins/refuses_lazymatch_kind_assign.cpp
  ACCEPTS pins/accepts_lazymatch_kind_assign.cpp)

loka_compile_pin(lazymatch-kind-copy
  REFUSES pins/refuses_lazymatch_kind_copy.cpp
  ACCEPTS pins/accepts_lazymatch_kind_copy.cpp)

loka_compile_pin(lazymatch-component
  REFUSES pins/refuses_lazymatch_component.cpp
  ACCEPTS pins/accepts_lazymatch_component.cpp)

loka_compile_pin(lazymatch-projection
  REFUSES pins/refuses_lazymatch_projection.cpp
  ACCEPTS pins/accepts_lazymatch_projection.cpp)

loka_compile_pin(lazymatch-height-missing
  REFUSES pins/refuses_lazymatch_height_missing.cpp
  ACCEPTS pins/accepts_lazymatch_height_missing.cpp)

loka_compile_pin(lazymatch-height-signature
  REFUSES pins/refuses_lazymatch_height_signature.cpp
  ACCEPTS pins/accepts_lazymatch_height_signature.cpp)

loka_compile_pin(lazymatch-height-nonconst
  REFUSES pins/refuses_lazymatch_height_nonconst.cpp
  ACCEPTS pins/accepts_lazymatch_height_nonconst.cpp)

loka_compile_pin(lazymatch-height-byvalue
  REFUSES pins/refuses_lazymatch_height_byvalue.cpp
  ACCEPTS pins/accepts_lazymatch_height_byvalue.cpp)

loka_compile_pin(lazymatch-kind-case
  REFUSES pins/refuses_lazymatch_kind_case.cpp
  ACCEPTS pins/accepts_lazymatch_kind_case.cpp)

loka_compile_pin(lazymatch-ninth-case
  REFUSES pins/refuses_lazymatch_ninth_case.cpp
  ACCEPTS pins/accepts_lazymatch_ninth_case.cpp)

loka_compile_pin(lazymatch-ninth-otherwise
  REFUSES pins/refuses_lazymatch_ninth_otherwise.cpp
  ACCEPTS pins/accepts_lazymatch_ninth_otherwise.cpp)

loka_compile_pin(lazymatch-after-otherwise
  REFUSES pins/refuses_lazymatch_after_otherwise.cpp
  ACCEPTS pins/accepts_lazymatch_after_otherwise.cpp)

loka_compile_pin(lazymatch-second-otherwise
  REFUSES pins/refuses_lazymatch_second_otherwise.cpp
  ACCEPTS pins/accepts_lazymatch_second_otherwise.cpp)

loka_compile_pin(lazymatch-empty
  REFUSES pins/refuses_lazymatch_empty.cpp
  ACCEPTS pins/accepts_lazymatch_empty.cpp)

loka_compile_pin(lazymatch-wrap
  REFUSES pins/refuses_lazymatch_wrap.cpp
  ACCEPTS pins/accepts_lazymatch_wrap.cpp)

loka_compile_pin(lazymatch-cells
  REFUSES pins/refuses_lazymatch_cells.cpp
  ACCEPTS pins/accepts_lazymatch_cells.cpp)

loka_compile_pin(lazymatch-dependent
  REFUSES pins/refuses_lazymatch_dependent.cpp
  ACCEPTS pins/accepts_lazymatch_dependent.cpp)

loka_compile_pin(lazymatch-seat-descriptor-budget
  REFUSES pins/refuses_lazymatch_seat_descriptor_budget.cpp
  ACCEPTS pins/accepts_lazymatch_seat_descriptor_budget.cpp)

loka_compile_pin(lazymatch-props-identity
  REFUSES pins/refuses_lazymatch_props_identity.cpp
  ACCEPTS pins/accepts_lazymatch_props_identity.cpp)

loka_compile_pin(lazy-offer-copy
  REFUSES pins/refuses_lazy_offer_copy.cpp
  ACCEPTS pins/accepts_lazy_offer_copy.cpp)

loka_compile_pin(lazy-offer-assign
  REFUSES pins/refuses_lazy_offer_assign.cpp
  ACCEPTS pins/accepts_lazy_offer_assign.cpp)

loka_compile_pin(lazy-offer-construct
  REFUSES pins/refuses_lazy_offer_construct.cpp
  ACCEPTS pins/accepts_lazy_offer_construct.cpp)
