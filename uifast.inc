; ============================================================
; 만든이: KimTaeWoo
; 도와준이: Lee.J.H
;  uifast.inc - 화면 갱신 줄이기 (V1.4.48T, 높은 영역)
;
;  왜: V1.4.46T 로그에서 메인 한 바퀴 ~200ms 중 표 줄 ~95ms, 상태 줄 ~65ms.
;      글자 그리기(text7.inc)는 화소 하나씩 만들어 넣어서 줄 하나(약 30글자)가 ~45ms 걸린다.
;      그런데 볼륨(CC7) / 팬(CC10) 이 올 때마다 줄 전체를 다시 그렸고,
;      어느 채널이든 컨트롤 체인지가 오면 상태 줄(선택 채널만 보여 줌)을 다시 그렸다.
;  바꾼 것:
;   - ch_dirty 값 2 = 숫자 칸(볼륨/팬/음색 번호)만 다시 그린다.  1 = 줄 전체 (그대로).
;   - 상태 줄은 선택 채널의 값이 바뀔 때만 (engine.inc), 그리고 ST_GAP 프레임에 한 번까지만 다시 그린다.
;  낮은 영역(8000h 아래)이 거의 차서 ui_rows 를 여기로 옮겼다.
; ============================================================
ST_GAP  equ     12              ; 상태 줄을 다시 그리는 최소 간격 (프레임, 약 0.2초)

; 바뀐 표 줄을 다시 그린다 (한 프레임에 ROWS_PER_FRAME 줄까지)
ui_rows:
        ld      a,ROWS_PER_FRAME
        ld      (ur_budget),a
        xor     a
        ld      (loop_ch),a
ur_l:   ld      a,(loop_ch)
        ld      e,a
        ld      d,0
        ld      hl,ch_dirty
        add     hl,de
        ld      a,(hl)
        or      a
        jr      z,ur_n
        ld      (hl),0
        ld      (ur_kind),a
        ld      hl,ch_level
        add     hl,de
        ld      a,(hl)
        ld      hl,ch_level_drawn
        add     hl,de
        ld      (hl),a
        ld      a,(ch_sel)      ; 선택 채널이 바뀌었으면 상태 줄도
        ld      b,a
        ld      a,(loop_ch)
        cp      b
        jr      nz,ur_d
        ld      a,1
        ld      (st_dirty),a
ur_d:   ld      a,(ur_kind)
        cp      2
        jr      z,ur_num
        call    draw_channel_row
        jr      ur_b
ur_num: call    draw_channel_nums
ur_b:   ld      hl,ur_budget
        dec     (hl)
        ret     z
ur_n:   ld      hl,loop_ch
        inc     (hl)
        ld      a,(hl)
        cp      16
        jr      c,ur_l
        ret
ur_budget: defb 0
ur_kind:   defb 0

; 상태 줄: 바뀌었어도 ST_GAP 프레임 안에 이미 그렸으면 다음으로 미룬다 (st_dirty 는 그대로 둔다)
ui_status_thr:
        ld      a,(st_dirty)
        or      a
        ret     z
        ld      hl,(isr_frames)
        ld      de,(st_last)
        or      a
        sbc     hl,de
        ld      a,h
        or      a
        jr      nz,ust_go
        ld      a,l
        cp      ST_GAP
        ret     c
ust_go: ld      hl,(isr_frames)
        ld      (st_last),hl
        jp      ui_status_fast  ; 바뀐 칸만 (V1.4.49T)
st_last: defw   0

; 컨트롤 체인지가 선택 채널의 것이면 상태 줄 다시 그리기 표시 (engine.inc).  A, B 바꿈
st_mark_ch:
        ld      a,(ch_sel)
        ld      b,a
        ld      a,(cur_ch)
        cp      b
        ret     nz
        ld      a,1
        ld      (st_dirty),a
        ret
