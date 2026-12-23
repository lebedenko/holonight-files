# Collapsible storage devices

## Intent

Users can unmount one partition while keeping other filesystems on the same drive available.
The drive header is the explicit target for removing the whole device without confirmation.

## Model and navigation

`DirectoryController.sidebarDevices` exposes a Files-local `SidebarDevicesModel`. It flattens
the shared `DevicesModel` groups into a header plus visible children. The shared model owns
filtering, ordering, capacity, opening, status messages and recovery to Home. Single volumes
and empty optical drives keep their shared actions.

The drive lifetime ID identifies a header and its expansion state. A change between zero and
some mounted visible partitions overrides the manual choice. Ordinary refreshes retain it.
Removing the drive drops the state. Changes to row identities reset the small list. Updates
with stable identities preserve delegates and their pointer state.

The sidebar cursor walks this same sequence. It follows a surviving target by ID and falls
back to the drive header when a partition disappears. The outer scroll area uses delegate
heights and reveals the reconciled cursor after layout. Enter and Space activate a header
or volume. Repeated x events are consumed so automatic collapse cannot escalate an unmount.

## Removal contract

The independent button and x dispatch the visible target ID. Grouped partitions can only
call `StorageController::unmount`. Headers use the installed storage policy and exclude
removal scopes containing another drive. Power-off submits the displayed scope, including
hidden members. Hardware eject requires a fresh matching scope and capability. The controller
serializes unmounts and stops on failure. Busy targets reject conflicting actions.
Files adds no forced operation, retry or confirmation.

## Acceptance

The portable GroupedStorage and PlacesWindow tests exercise mount transitions, reconnect,
cursor recovery, independent clicks, held keys, hidden volumes, stale scopes, sibling slots,
unsupported power-off, failed unmount and ordered removal. Existing FilesStorage tests cover
single-volume policy and recovery. Manually check the native header hit area, tooltip and
keyboard focus in a short window. With a disposable external drive, unmount one partition,
verify its sibling stays accessible, then remove the drive from its collapsed header.
