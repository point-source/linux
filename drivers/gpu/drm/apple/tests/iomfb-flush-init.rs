// SPDX-License-Identifier: GPL-2.0-or-later
//! Pure actual-container fixtures. Host/RPC continuation tests are a separate user harness.
use super::*;

macro_rules! check {
    ($condition:expr) => {
        if !$condition { return line!() as c_int; }
    };
}

fn snapshot(visible: bool, changed: bool, color: bool) -> FlushSnapshot {
    // SAFETY: This fixture consists entirely of integer, byte-array and boolean fields.
    let mut snap: FlushSnapshot = unsafe { core::mem::zeroed() };
    snap.crtc_enable = true;
    snap.crtc_active = true;
    snap.planes_changed = changed;
    snap.color_mgmt_changed = color;
    if visible {
        let p = &mut snap.planes[0];
        p.present = true;
        p.visible = true;
        p.surf_idx = 0;
        p.src_w = 64;
        p.src_h = 64;
        p.dst_w = 64;
        p.dst_h = 64;
        p.iova = 4096;
    }
    snap
}

fn wire_metadata(engine: &IomfbEngine) -> (u32, u32) {
    // SAFETY: These cases encode M4 before reading its exact source wire container.
    let req = unsafe { &*(engine.swap_buf.as_ptr().cast::<m4::wire::SwapSubmitReq>()) };
    (req.swap.swap_enabled.get(), req.surf_null.iter().filter(|&&v| v == 0).count() as u32)
}

#[no_mangle]
pub(super) extern "C" fn dcp_rs_flush_init_test(case: u32) -> c_int {
    let Ok(mut engine) = IomfbEngine::new(ChipProfile::M4, ptr::null_mut(), ptr::null_mut()) else {
        return -12;
    };
    let st = HostState::default();
    let visible = snapshot(true, true, false);
    let initial = IOMFB_SET_BACKGROUND | 0x7;
    match case {
        0 => {
            let intent = engine.encode_flush_swap(&st, &visible, 1).unwrap();
            check!(!engine.surfaces_cleared && intent.initializes_surfaces);
            check!(wire_metadata(&engine) == (initial, 1));
            let submitted = engine.flush_submission_intent(intent);
            check!(engine.commit_flush_initialization(submitted, 0));
            check!(engine.surfaces_cleared);
        }
        1 => {
            check!(engine.encode_flush_swap(&st, &snapshot(false, false, false), 1).is_none());
            check!(!engine.surfaces_cleared && engine.swap_buf_flush_intent.is_none());
            let intent = engine.encode_flush_swap(&st, &visible, 2).unwrap();
            check!(intent.initializes_surfaces && wire_metadata(&engine) == (initial, 1));
        }
        2 => {
            let intent = engine.encode_flush_swap(&st, &visible, 1).unwrap();
            let submitted = engine.flush_submission_intent(intent);
            check!(!engine.commit_flush_initialization(submitted, 7));
            check!(!engine.surfaces_cleared);
            let retry = engine.encode_flush_swap(&st, &visible, 2).unwrap();
            check!(retry.initializes_surfaces && wire_metadata(&engine) == (initial, 1));
        }
        3 => {
            let intent = engine.encode_flush_swap(&st, &visible, 1).unwrap();
            let submitted = engine.flush_submission_intent(intent);
            check!(engine.commit_flush_initialization(submitted, 0));
            let next = engine.encode_flush_swap(&st, &visible, 2).unwrap();
            check!(!next.initializes_surfaces && wire_metadata(&engine) == (1, 1));
            check!(!engine.commit_flush_initialization(next, 9) && engine.surfaces_cleared);
            check!(!engine.commit_flush_initialization(next, 0) && engine.surfaces_cleared);
        }
        4 | 5 => {
            let snap = snapshot(false, case == 5, case == 4);
            let intent = engine.encode_flush_swap(&st, &snap, 1).unwrap();
            check!(wire_metadata(&engine) == (initial, 0));
            let submitted = engine.flush_submission_intent(intent);
            check!(engine.commit_flush_initialization(submitted, 0));
        }
        6 => {
            let mut snap = visible;
            snap.planes[1] = snap.planes[0]; // Same surface slot is encoded only once.
            snap.planes[2] = snap.planes[0];
            snap.planes[2].surf_idx = 255; // Invalid indices never enter the body.
            let intent = engine.encode_flush_swap(&st, &snap, 1).unwrap();
            check!(intent.visible_planes == 1 && wire_metadata(&engine) == (initial, 1));
        }
        7 => {
            let intent = engine.encode_flush_swap(&st, &visible, 1).unwrap();
            engine.encode_clear_swap(&st); // Before push_raw copies the body.
            let submitted = engine.flush_submission_intent(intent);
            check!(wire_metadata(&engine) == (initial, 0));
            check!(!submitted.initializes_surfaces && submitted.visible_planes == 0);
            check!(!engine.commit_flush_initialization(submitted, 0) && !engine.surfaces_cleared);
            let next = engine.encode_flush_swap(&st, &visible, 2).unwrap();
            check!(next.initializes_surfaces && wire_metadata(&engine) == (initial, 1));
        }
        8 => {
            let intent = engine.encode_flush_swap(&st, &visible, 1).unwrap();
            let submitted = engine.flush_submission_intent(intent);
            // push_raw has copied this request before any later scratch writer.
            let Ok(mut copied) = KBox::new([0u8; MAX_SWAP_BUF], GFP_KERNEL) else { return -12; };
            copied[..engine.swap_buf_len].copy_from_slice(&engine.swap_buf[..engine.swap_buf_len]);
            engine.encode_clear_swap(&st);
            // SAFETY: copied contains the actual full M4 request, independently of scratch.
            let req = unsafe { &*(copied.as_ptr().cast::<m4::wire::SwapSubmitReq>()) };
            check!(req.swap.swap_enabled.get() == initial && req.surf_null[0] == 0);
            check!(submitted.initializes_surfaces && submitted.visible_planes == 1);
            check!(engine.commit_flush_initialization(submitted, 0) && engine.surfaces_cleared);
        }
        9 => {
            for sequence in [0, 1, u64::MAX] {
                let intent = engine.encode_flush_swap(&st, &visible, sequence).unwrap();
                check!(intent.sequence == sequence);
                // Diagnostic value has no effect on admission or accepted commit.
                let submitted = engine.flush_submission_intent(intent);
                check!(engine.commit_flush_initialization(submitted, 0));
                engine.surfaces_cleared = false; // Independent fixture scope.
            }
        }
        10 => {
            let start = SwapStartRespV26 { swap_id: Le32::new(23), ret: Le32::new(0) };
            let submit = SwapSubmitRespV26::default();
            // SAFETY: Both response containers initialize every source-defined wire byte.
            let start_bytes = unsafe {
                slice::from_raw_parts((&start as *const SwapStartRespV26).cast::<u8>(),
                                      size_of::<SwapStartRespV26>())
            };
            let submit_bytes = unsafe {
                slice::from_raw_parts((&submit as *const SwapSubmitRespV26).cast::<u8>(),
                                      size_of::<SwapSubmitRespV26>())
            };
            for n in 0..start_bytes.len() {
                check!(engine.parse_swap_start_id(&start_bytes[..n]).1 != 0);
            }
            for n in 0..submit_bytes.len() {
                check!(engine.parse_swap_submit_ret(&submit_bytes[..n]) != 0);
            }
            check!(engine.parse_swap_start_id(start_bytes) == (23, 0));
            check!(engine.parse_swap_submit_ret(submit_bytes) == 0);
            check!(!engine.surfaces_cleared);
        }
        _ => return -22,
    }
    0
}
