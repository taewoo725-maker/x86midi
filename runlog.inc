; ============================================================
; 만든이: KimTaeWoo
; 도와준이: Lee.J.H
;  runlog.inc - [테스트모드] 진단 로그 X86MIDI.LOG (V1.4.39T, 1초 표 V1.4.41T)
;
;  왜: 끊김 원인을 화면 숫자로 받아 적지 않고, 프로그램이 곡마다 숫자를 파일에 남긴다.
;  언제 쓰나: 곡을 바꿀 때(새 곡을 열기 바로 전) 와 끝낼 때, 방금까지 틀던 곡의 숫자를 한 묶음 덧붙인다.
;      재생 중에는 쓰지 않는다 (디스크를 건드리면 그것이 또 끊김이 된다).
;  어디에: 프로그램을 시작한 폴더의 X86MIDI.LOG (F4 로 폴더를 옮겨도 같은 파일).  계속 덧붙인다.
;  버퍼: 쓰는 순간에는 연주가 멈춰 있어 트랙 창(TBUF)이 비어 있으므로 그것을 빌린다.
;
;  1초 표 (V1.4.41T): 재생 1초마다 아래를 모아, 무엇이든 이상하면 한 줄(ROWS 한 칸 8바이트)로 남긴다.
;      T    = 그 1초가 끝난 재생 시각 (초.프레임)
;      CPU  = 그 1초 동안 1ms 인터럽트(H.KEYI 안 우리 코드)가 쓴 시간 % (8253 카운터2 로 잰다.  BIOS 가 쓰는 몫은 빠져 있다)
;      ISR  = 그 1초 동안 1ms 인터럽트 한 번이 가장 오래 걸린 시간 (us, 16us 단위)
;      LOST = 놓쳐서 채워 넣은 1ms 수
;      Q    = 출력 큐가 밀려 엔진을 쉰 횟수
;      S    = 트랙 자료가 모자란 횟수
;      MAIN = 메인 한 바퀴가 가장 오래 걸린 프레임 수
;      남기는 조건: CPU 50% 이상, 또는 LOST / Q / S 가 0 이 아님, 또는 MAIN 3 이상
; ============================================================
_CURDRV equ     19h
LOGBUF  equ     TBUF
GETCPU  equ     0183h           ; turbo R 본체 롬: A = 0 Z80 / 1 R800 ROM / 2 R800 DRAM

rl_fname:   defb "X86MIDI.LOG",0
rl_t_start: defb 13,10,"=== X86MIDI V1.4.56T START  TPA ",0
rl_t_cpu:   defb "  CPU ",0
rl_t_fps:   defb "  FPS ",0
rl_t_hk:    defb 13,10,"  KEYI",0
rl_t_ht:    defb "  TIMI",0
rl_t_rch:   defb "  CH ",0
rl_t_rchm:  defb "%  CHMAX ",0
rl_t_us:    defb "us",0
kc0:        defw 0              ; 훅 체인을 부르기 바로 전 카운터2 값
s_chain:    defw 0              ; 이번 1초 훅 체인 시간 합 (16us 단위)
s_cmax:     defb 0              ; 이번 1초 훅 체인 한 번 최장 (16us 단위)
song_ch_max: defb 0             ; 곡 전체 1초 체인 % 최대
rl_t_row:   defb 13,10,"  T ",0
rl_t_rcpu:  defb "  CPU ",0
rl_t_risr:  defb "%  ISR ",0
rl_t_rlost: defb "us  LOST ",0
rl_t_rq:    defb "  Q ",0
rl_t_rs:    defb "  S ",0
rl_t_rm:    defb "  MAIN ",0
rl_t_drop:  defb 13,10,"  ROWS DROPPED ",0
rl_t_song:  defb "SONG ",0
rl_t_noname:defb "(NO NAME)",0
rl_t_esc:   defb "EXIT ESC",0
rl_t_abort: defb "ABORT ERR ",0
rl_t_ab2:   defb "  B ",0
rl_t_rows:  defb "  ROWS ",0
rl_t_werr:  defb "  WERR ",0
rl_err:     defb 0              ; 앞서 로그 쓰기에 실패한 DOS 오류 번호 (다음 줄에 적는다)
rl_sec:     defw 0
rl_rowp:    defw 0              ; 쓸 때 읽는 자리
rl_cpu:     defb 0FFh           ; turbo R CPU 모드 (FFh = turbo R 아님)

; 1초 모으기 (인터럽트가 쓴다)
kt0:        defw 0              ; 이번 1ms 인터럽트가 시작할 때 카운터2 값
s_busy:     defw 0              ; 이번 1초 인터럽트 시간 합 (16us 단위)
s_hmax:     defb 0              ; 이번 1초 가장 긴 한 번 (16us 단위)
s_lost:     defb 0
s_q:        defb 0
s_s:        defb 0
s_m:        defb 0              ; (메인이 쓴다)
s_fr:       defb 0              ; 이번 1초 안의 프레임 수
row_n:      defb 0
row_drop:   defw 0
song_cpu_max: defb 0            ; 곡 전체에서 가장 높은 CPU %
song_isr_max: defb 0            ; 곡 전체에서 가장 긴 한 번 (16us 단위)

; 이름표, 값 주소, 크기(1 / 2).  이름표 0 = 끝
rl_tab:
        defw    rl_l1,rl_sec
        defb    2
        defw    rl_l2,song_ended
        defb    1
        defw    rl_l3,smem_why
        defb    1
        defw    rl_l4,smem_nseg
        defb    1
        defw    rl_l21,smem_need
        defb    1
        defw    rl_l22,smem_got
        defb    1
        defw    rl_l5,tick_state
        defb    1
        defw    rl_l6,tick_p10
        defb    2
        defw    rl_l8,tick_irqs
        defb    2
        defw    rl_l9,tick_ran
        defb    2
        defw    rl_l10,tick_lost
        defb    2
        defw    rl_l20,tick_polled
        defb    2
        defw    rl_l12,mq_skip
        defb    2
        defw    rl_l13,mq_max
        defb    1
        defw    rl_l14,mq_out
        defb    2
        defw    rl_l15,starve_count
        defb    2
        defw    rl_l17,song_cpu_max
        defb    1
        defw    rl_l18,song_isr_max
        defb    1
        defw    rl_l19,song_ch_max
        defb    1
        defw    0
rl_l1:  defb "  SEC ",0
rl_l2:  defb "  END ",0
rl_l3:  defb "  MEM ",0
rl_l4:  defb "  SEG ",0
rl_l21: defb "  NEED ",0
rl_l22: defb "  GOT ",0
rl_l5:  defb 13,10,"  TICK ",0
rl_l6:  defb "  P10 ",0
rl_l8:  defb "  IRQ ",0
rl_l9:  defb "  RAN ",0
rl_l10: defb "  LOST ",0
rl_l12: defb 13,10,"  QSKIP ",0
rl_l13: defb "  QMAX ",0
rl_l14: defb "  OUT ",0
rl_l15: defb "  STARVE ",0
rl_l17: defb 13,10,"  CPUMAX% ",0
rl_l18: defb "  ISRMAX/16us ",0
rl_l19: defb "  CHAINMAX% ",0
rl_l20: defb "  POLL ",0

; 곡마다 0 으로 되돌릴 2바이트 / 1바이트 칸
rl_zero2: defw tick_irqs,tick_ran,tick_lost,mq_skip,mq_out,starve_count,isr_skip,stats_prev_irq,stats_prev_lost,row_drop,s_busy,s_chain,tick_polled,0
rl_zero1: defw snap_on,tick_adv_max,mq_max,row_n,s_hmax,s_lost,s_q,s_s,s_m,s_fr,song_cpu_max,song_isr_max,s_cmax,song_ch_max,s_lat,s_md,s_mp,s_mk,s_ms,0

; ---- 1ms 인터럽트 끝: 원래 훅 체인(다른 프로그램)을 불러 걸린 시간을 잰다 (V1.4.44T) ----
;  keyi_entry 가 jp keyi_old 대신 여기로 뛴다 (레지스터는 BIOS 가 준 그대로).
;  체인의 마지막 RET 이 여기로 돌아오고, 여기의 RET 이 BIOS 로 돌아간다.
keyi_chain_t:
        push    af
        push    de
        push    hl
        call    kt_read
        ld      (kc0),hl
        pop     hl
        pop     de
        pop     af
        call    keyi_old
        push    af
        push    de
        push    hl
        call    kt_read
        ex      de,hl
        ld      hl,(kc0)
        or      a
        sbc     hl,de
        jr      nc,kct_p
        ld      de,TICK_COUNT
        add     hl,de
kct_p:  add     hl,hl
        add     hl,hl           ; H = 16us 단위
        ld      a,h
        ld      hl,s_cmax
        cp      (hl)
        jr      c,kct_m
        ld      (hl),a
kct_m:  ld      e,a
        ld      d,0
        ld      hl,(s_chain)
        add     hl,de
        ld      (s_chain),hl
        pop     hl
        pop     de
        pop     af
        ret

; A = 바이트 -> 두 자리 16진수
rl_hex: push    af
        rrca
        rrca
        rrca
        rrca
        call    rl_hx1
        pop     af
rl_hx1: and     0Fh
        add     a,'0'
        cp      '9'+1
        jr      c,rlh_c
        add     a,7
rlh_c:  jp      sb_chr

; HL = 훅 5바이트 -> " xx xx xx xx xx"
rl_hook:ld      b,5
rlk_l:  push    bc
        push    hl
        ld      a,' '
        call    sb_chr
        pop     hl
        ld      a,(hl)
        inc     hl
        push    hl
        call    rl_hex
        pop     hl
        pop     bc
        djnz    rlk_l
        ret

; HL = 16us 단위 합 -> A = % (합 / 625)
rl_pct: ld      de,625
        ld      c,0
rlp_l:  or      a
        sbc     hl,de
        jr      c,rlp_d
        inc     c
        jr      rlp_l
rlp_d:  ld      a,c
        ret

; ---- 8253 카운터2 지금 값 -> HL (아래로 센다, 4000 -> 1) ----
kt_read:
        ld      a,80h           ; 카운터2 값 붙잡기
        out     (T8253_CTL),a
        in      a,(T8253_C2)
        ld      l,a
        in      a,(T8253_C2)
        ld      h,a
        ret

; ---- 1ms 인터럽트 시작 / 끝 (keyi_entry 가 부른다.  AF, DE, HL 바꿈) ----
kt_start:
        call    kt_read
        ld      (kt0),hl
        ex      de,hl           ; 인터럽트가 늦게 들어온 시간 = TICK_COUNT - 지금 값 (V1.4.45T)
        ld      hl,TICK_COUNT
        or      a
        sbc     hl,de
        add     hl,hl
        add     hl,hl           ; H = 16us 단위
        ld      a,h
        ld      hl,s_lat
        cp      (hl)
        ret     c
        ld      (hl),a
        ret

; ---- 메인 단계 시간 (V1.4.45T): turbo R 시스템 타이머 E7h (윗 바이트 = 약 1ms) ----
;  인터럽트를 막아도 흐르는 시계라 메인이 DI 로 오래 있어도 잴 수 있다.  turbo R 이 아니면 0 근처.
mt0:    defb    0
mt_mark:
        in      a,(0E7h)
        ld      (mt0),a
        ret
; HL = 이 단계의 1초 최대 칸.  지난 표시부터 지금까지(ms)를 비교해 두고, 표시를 지금으로
mt_lap: in      a,(0E7h)
        ld      b,a
        ld      a,(mt0)
        ld      c,a
        ld      a,b
        ld      (mt0),a
        sub     c
        cp      (hl)
        ret     c
        ld      (hl),a
        ret
s_lat:  defb    0               ; 1초 동안 1ms 인터럽트가 가장 늦게 들어온 시간 (16us 단위)
s_md:   defb    0               ; 메인: 막대 줄이기 (ms 최대)
s_mp:   defb    0               ; 메인: 곡 끝/시작/AB/미리 읽기
s_mk:   defb    0               ; 메인: 키 읽기와 공통 키
s_ms:   defb    0               ; 메인: 화면 갱신 (screen_frame)
s_eng:  defb    0               ; 1ms 무거운 인터럽트 안 엔진(tick_run_engine) 한 번 최장 (16us) (V1.4.46T)
s_uh:   defb    0               ; 화면: keys_handle 등 ui_update 앞 (ms)
s_ukb:  defb    0               ; 화면: 건반 다시 그리기 ui_keys
s_ulv:  defb    0               ; 화면: 소리 막대 ui_levels
s_urw:  defb    0               ; 화면: 표 줄 ui_rows
s_ust:  defb    0               ; 화면: 상태/버튼/슬라이더/템포
s_urt:  defb    0               ; 화면: 돌아가며 그리는 것 (시간/탐색/동시발음/마디)
s_vw:   defw    0               ; 1초 동안 VDP 명령을 기다린 시간 합 (62.5us 단위)
ROW_COPY equ    14              ; 줄에 복사하는 칸 수 (s_lat ~ s_vw)
mt_s0:  defb    0               ; 화면 갱신 시작 시각 (E7h)
vw0:    defw    0               ; vwait 시작 시각 (E6h/E7h)
rl_t_eng:  defb 13,10,"         ENG ",0
rl_t_uh:   defb "us  SCREEN(ms) HANDLE ",0
rl_t_ukb:  defb "  KEYS ",0
rl_t_ulv:  defb "  LEVELS ",0
rl_t_urw:  defb "  ROWS ",0
rl_t_ust:  defb "  STATUS ",0
rl_t_urt:  defb "  ROTATE ",0
rl_t_vw:   defb "  VDPWAIT ",0

; ---- 무거운 1ms 인터럽트에서 엔진이 끝난 때 (kt0 부터): 최장을 s_eng 에 ----
kt_eng: call    kt_read
        ex      de,hl
        ld      hl,(kt0)
        or      a
        sbc     hl,de
        jr      nc,ke_p
        ld      de,TICK_COUNT
        add     hl,de
ke_p:   add     hl,hl
        add     hl,hl
        ld      a,h
        ld      hl,s_eng
        cp      (hl)
        ret     c
        ld      (hl),a
        ret

; ---- ui_update 를 단계별 시간을 재며 (player_ui.inc 와 같은 순서) ----
ui_update_t:
        ld      hl,s_uh
        call    mt_lap
        call    ui_keys
        ld      hl,s_ukb
        call    mt_lap
        call    ui_levels
        ld      hl,s_ulv
        call    mt_lap
        call    ui_rows
        ld      hl,s_urw
        call    mt_lap
        call    ui_st
        ld      hl,s_ust
        call    mt_lap
        call    ui_rot
        ld      hl,s_urt
        jp      mt_lap

; ---- 화면 갱신 전체 시간 ----
mt_smark:
        in      a,(0E7h)
        ld      (mt_s0),a
        ret
mt_stotal:
        in      a,(0E7h)
        ld      hl,mt_s0
        sub     (hl)
        ld      hl,s_ms
        cp      (hl)
        ret     c
        ld      (hl),a
        ret

; ---- vwait 시간 (레지스터는 AF 만 바꾼다) ----
vw_t0:  push    hl
        in      a,(0E6h)
        ld      l,a
        in      a,(0E7h)
        ld      h,a
        ld      (vw0),hl
        pop     hl
        ret
vw_t1:  push    hl
        push    de
        in      a,(0E6h)
        ld      l,a
        in      a,(0E7h)
        ld      h,a
        ld      de,(vw0)
        or      a
        sbc     hl,de           ; 3.9us 단위
        ld      a,l             ; >> 4  -> 62.5us 단위
        srl     h
        rra
        srl     h
        rra
        srl     h
        rra
        srl     h
        rra
        ld      l,a
        ld      de,(s_vw)
        add     hl,de
        jr      nc,vwt_s
        ld      hl,0FFFFh
vwt_s:  ld      (s_vw),hl
        pop     de
        pop     hl
        ret
rl_t_lat:  defb 13,10,"         LAT ",0
rl_t_mdk:  defb "us  MAIN(ms) DECAY ",0
rl_t_mp:   defb "  PRE ",0
rl_t_mk:   defb "  KEY ",0
rl_t_ms:   defb "  SCREEN ",0
kt_end:
        call    kt_read
        ex      de,hl
        ld      hl,(kt0)
        or      a
        sbc     hl,de           ; 시작 - 끝 (아래로 세므로)
        jr      nc,kte_p
        ld      de,TICK_COUNT   ; 다시 채워졌다 (한 바퀴 넘김)
        add     hl,de
kte_p:  add     hl,hl
        add     hl,hl           ; H = 카운트 / 64 = 16us 단위 (4MHz)
        ld      a,h
        ld      hl,s_hmax
        cp      (hl)
        jr      c,kte_m
        ld      (hl),a
kte_m:  ld      e,a
        ld      d,0
        ld      hl,(s_busy)
        add     hl,de
        ld      (s_busy),hl
        ret

; ---- 놓친 1ms 를 채울 때 (A = 채운 수, A 보존) ----
sec_add_lost:
        push    af
        ld      hl,s_lost
        add     a,(hl)
        jr      nc,sal_s
        ld      a,255
sal_s:  ld      (hl),a
        pop     af
        ret

; ---- HL = 1바이트 칸: 1 늘린다 (255 에서 멈춤) ----
sec_inc:
        inc     (hl)
        ret     nz
        dec     (hl)
        ret

; ---- 메인 루프에서: A = 한 바퀴에 지난 프레임 수 (가장 큰 값을 남긴다) ----
sec_main:
        ld      hl,s_m
        cp      (hl)
        ret     c
        ld      (hl),a
        ret

; ---- 프레임 인터럽트마다 (재생 중): 1초가 차면 한 줄로 정리 ----
sec_tick:
        ld      a,(play_state)
        cp      PLAY_RUN
        ret     nz
        ld      hl,s_fr
        inc     (hl)
        ld      a,(fps)
        cp      (hl)
        ret     nz
        ld      (hl),0
        ld      hl,(s_chain)    ; 체인 % (V1.4.44T)
        call    rl_pct
        ld      b,a             ; B = 체인 %
        ld      hl,song_ch_max
        cp      (hl)
        jr      c,st_c0
        ld      (hl),a
st_c0:  ld      hl,(s_busy)     ; CPU % = 합(16us) * 16 / 1000000 * 100 = 합 / 625
        call    rl_pct
        ld      c,a             ; C = CPU %
        ld      hl,song_cpu_max
        cp      (hl)
        jr      c,st_c1
        ld      (hl),a
st_c1:  ld      a,(s_hmax)
        ld      hl,song_isr_max
        cp      (hl)
        jr      c,st_c2
        ld      (hl),a
st_c2:  ld      a,c             ; 남길까?
        add     a,b
        cp      50
        jr      nc,st_row
        ld      a,(s_lost)
        ld      hl,s_q
        or      (hl)
        ld      hl,s_s
        or      (hl)
        jr      nz,st_row
        ld      a,(s_m)
        cp      3
        jr      c,st_clr
st_row: ld      a,(row_n)
        cp      ROW_MAX
        jr      nc,st_full
        inc     a
        ld      (row_n),a
        dec     a
        ld      l,a
        ld      h,0
        add     hl,hl
        add     hl,hl
        add     hl,hl           ; HL = 8n
        ld      d,h
        ld      e,l
        add     hl,hl           ; 16n
        add     hl,de           ; 24n (V1.4.46T: 줄 24바이트 = 10 + ROW_COPY)
        ld      de,ROWS
        add     hl,de
        ld      de,(play_frames)
        ld      (hl),e
        inc     hl
        ld      (hl),d
        inc     hl
        ld      (hl),c          ; CPU %
        inc     hl
        ld      a,(s_hmax)
        ld      (hl),a
        inc     hl
        ld      a,(s_lost)
        ld      (hl),a
        inc     hl
        ld      a,(s_q)
        ld      (hl),a
        inc     hl
        ld      a,(s_s)
        ld      (hl),a
        inc     hl
        ld      a,(s_m)
        ld      (hl),a
        inc     hl
        ld      (hl),b          ; 체인 %
        inc     hl
        ld      a,(s_cmax)
        ld      (hl),a
        ld      de,s_lat        ; + LAT, DECAY, PRE, KEY, SCREEN (V1.4.45T) + ENG, 화면 6칸, VDPWAIT (V1.4.46T)
        ld      b,ROW_COPY
st_cp:  inc     hl
        ld      a,(de)
        ld      (hl),a
        inc     de
        djnz    st_cp
        jr      st_clr
st_full:ld      hl,(row_drop)
        inc     hl
        ld      (row_drop),hl
st_clr: ld      hl,0
        ld      (s_busy),hl
        ld      (s_chain),hl
        xor     a
        ld      (s_hmax),a
        ld      (s_cmax),a
        ld      hl,s_lat        ; s_lat ~ s_vw 를 0 으로
        ld      b,ROW_COPY
st_z:   ld      (hl),a
        inc     hl
        djnz    st_z
        ld      (s_lost),a
        ld      (s_q),a
        ld      (s_s),a
        ld      (s_m),a
        ret

; DE = 재생 프레임 -> "초.프레임" 을 붙인다
rl_time:
        ld      hl,0            ; HL = 초
        ld      a,(fps)
        ld      c,a
        ld      b,0
rt_l:   ex      de,hl           ; HL = 남은 프레임, DE = 초
        or      a
        sbc     hl,bc
        jr      c,rt_d
        ex      de,hl
        inc     hl
        jr      rt_l
rt_d:   add     hl,bc
        ld      a,l             ; A = 남은 프레임
        push    af
        ex      de,hl           ; HL = 초
        call    sb_dec16
        ld      a,'.'
        call    sb_chr
        pop     af
        jp      sb_pad2

; (rl_rowp) 의 다음 바이트 -> A, rl_rowp 한 칸 앞으로
rl_rb:  ld      hl,(rl_rowp)
        ld      a,(hl)
        inc     hl
        ld      (rl_rowp),hl
        ret

; 이름표 HL 을 붙이고, 줄의 다음 바이트를 숫자로
rl_rfld:call    sb_str
        call    rl_rb
        jp      sb_dec

; 1초 표를 한 줄씩 붙인다
rl_rows:
        ld      hl,ROWS
        ld      (rl_rowp),hl
        ld      a,(row_n)
        or      a
        jp      z,rlr_drop
        ld      b,a
rlr_l:  push    bc
        ld      hl,rl_t_row
        call    sb_str
        call    rl_rb
        ld      e,a
        call    rl_rb
        ld      d,a
        call    rl_time         ; T
        ld      hl,rl_t_rcpu
        call    rl_rfld         ; CPU %
        ld      hl,rl_t_risr
        call    sb_str
        call    rl_rb           ; ISR = 값 * 16 us
        ld      l,a
        ld      h,0
        add     hl,hl
        add     hl,hl
        add     hl,hl
        add     hl,hl
        call    sb_dec16
        ld      hl,rl_t_rlost
        call    rl_rfld         ; LOST
        ld      hl,rl_t_rq
        call    rl_rfld         ; Q
        ld      hl,rl_t_rs
        call    rl_rfld         ; S
        ld      hl,rl_t_rm
        call    rl_rfld         ; MAIN
        ld      hl,rl_t_rch
        call    rl_rfld         ; 체인 % (V1.4.44T)
        ld      hl,rl_t_rchm
        call    sb_str
        call    rl_rb           ; 체인 한 번 최장 = 값 * 16 us
        ld      l,a
        ld      h,0
        add     hl,hl
        add     hl,hl
        add     hl,hl
        add     hl,hl
        call    sb_dec16
        ld      hl,rl_t_us
        call    sb_str
        ld      hl,rl_t_lat     ; 다음 줄: 인터럽트 늦음 + 메인 단계별 최대 ms (V1.4.45T)
        call    sb_str
        call    rl_rb
        ld      l,a
        ld      h,0
        add     hl,hl
        add     hl,hl
        add     hl,hl
        add     hl,hl
        call    sb_dec16
        ld      hl,rl_t_mdk
        call    rl_rfld         ; DECAY
        ld      hl,rl_t_mp
        call    rl_rfld         ; PRE
        ld      hl,rl_t_mk
        call    rl_rfld         ; KEY
        ld      hl,rl_t_ms
        call    rl_rfld         ; SCREEN
        ld      hl,rl_t_eng     ; 셋째 줄 (V1.4.46T)
        call    sb_str
        call    rl_rb           ; ENG = 값 * 16 us
        ld      l,a
        ld      h,0
        add     hl,hl
        add     hl,hl
        add     hl,hl
        add     hl,hl
        call    sb_dec16
        ld      hl,rl_t_uh
        call    rl_rfld
        ld      hl,rl_t_ukb
        call    rl_rfld
        ld      hl,rl_t_ulv
        call    rl_rfld
        ld      hl,rl_t_urw
        call    rl_rfld
        ld      hl,rl_t_ust
        call    rl_rfld
        ld      hl,rl_t_urt
        call    rl_rfld
        ld      hl,rl_t_vw
        call    sb_str
        call    rl_rb           ; VDPWAIT = 2바이트 (62.5us 단위) -> ms
        ld      e,a
        call    rl_rb
        ld      h,a
        ld      l,e
        srl     h
        rr      l
        srl     h
        rr      l
        srl     h
        rr      l
        srl     h
        rr      l
        call    sb_dec16
        pop     bc
        dec     b               ; (djnz 가 닿지 않아 dec/jp)
        jp      nz,rlr_l
rlr_drop:
        ld      hl,(row_drop)
        ld      a,h
        or      l
        ret     z
        push    hl
        ld      hl,rl_t_drop
        call    sb_str
        pop     hl
        jp      sb_dec16

; ---- 시작할 때 한 번: 로그 파일 이름을 만들고 머리 줄을 쓴다 ----
runlog_init:
        ld      c,_CURDRV
        call    BDOS            ; A = 지금 드라이브 (0 = A:)
        add     a,'A'
        ld      hl,LOG_PATH
        ld      (hl),a
        inc     hl
        ld      (hl),':'
        inc     hl
        ld      (hl),'\'
        inc     hl
        push    hl
        ex      de,hl           ; DE = 폴더 이름 자리
        ld      b,0
        ld      c,_GETCD        ; 지금 폴더 (드라이브와 맨 앞 \ 없이)
        call    BDOS
        pop     hl
        or      a
        jr      z,rli_e
        ld      (hl),0          ; 못 얻으면 뿌리 폴더
rli_e:  ld      a,(hl)          ; 끝을 찾는다
        or      a
        jr      z,rli_z
        inc     hl
        jr      rli_e
rli_z:  dec     hl
        ld      a,(hl)
        inc     hl
        cp      '\'
        jr      z,rli_n
        ld      (hl),'\'
        inc     hl
rli_n:  ex      de,hl
        ld      hl,rl_fname
        ld      bc,12
        ldir
        xor     a
        ld      (LOG_NAME),a
        ld      a,(EXPTBL)      ; MSX 판 (본체 롬 002Dh): 3 = turbo R 이면 CPU 모드를 묻는다
        ld      hl,002Dh
        call    RDSLT
        ei
        cp      3
        jr      c,rli_cpu
        ld      ix,GETCPU
        ld      iy,(EXPTBL-1)
        call    CALSLT
        ei
        and     3
        ld      (rl_cpu),a
rli_cpu:call    rl_begin
        ld      hl,rl_t_start
        call    sb_str
        ld      hl,(0006h)
        call    sb_dec16
        ld      hl,rl_t_cpu     ; CPU 0 = Z80, 1 = R800 ROM, 2 = R800 DRAM, 255 = turbo R 아님
        call    sb_str
        ld      a,(rl_cpu)
        call    sb_dec
        ld      hl,rl_t_fps
        call    sb_str
        ld      a,(fps)
        call    sb_dec
        ld      hl,rl_t_hk      ; 다른 프로그램이 걸어 둔 훅 (V1.4.44T)
        call    sb_str
        ld      hl,0FD9Ah
        call    rl_hook
        ld      hl,rl_t_ht
        call    sb_str
        ld      hl,0FD9Fh
        call    rl_hook
        jp      rl_write

; ---- 새 곡이 열렸을 때: 곡 이름을 기억 ----
runlog_name:
        call    base_name       ; HL = 이름
        ld      de,LOG_NAME
        ld      b,15
rln_l:  ld      a,(hl)
        ld      (de),a
        or      a
        ret     z
        inc     hl
        inc     de
        djnz    rln_l
        xor     a
        ld      (de),a
        ret

; ---- 곡을 바꾸기 직전 / 끝낼 때: 방금까지 틀던 곡의 숫자를 쓰고 0 으로 ----
runlog_song:
        ld      hl,song_frames
        call    frames_to_sec
        ld      (rl_sec),hl
        call    rl_begin
        ld      hl,rl_t_song
        call    sb_str
        ld      hl,LOG_NAME
        ld      a,(hl)
        or      a
        jr      nz,rls_nm
        ld      hl,rl_t_noname  ; 곡 이름이 비어 있어도 숫자는 남긴다 (V1.4.43T)
rls_nm: call    sb_str
        ld      hl,rl_tab
rls_f:  ld      e,(hl)          ; DE = 이름표
        inc     hl
        ld      d,(hl)
        inc     hl
        ld      a,d
        or      e
        jr      z,rls_w
        push    hl
        ex      de,hl
        call    sb_str
        pop     hl
        ld      e,(hl)          ; DE = 값 주소
        inc     hl
        ld      d,(hl)
        inc     hl
        ld      a,(hl)          ; A = 크기
        inc     hl
        push    hl
        ex      de,hl
        cp      2
        jr      z,rls_2
        ld      a,(hl)
        call    sb_dec
        jr      rls_n
rls_2:  ld      a,(hl)
        inc     hl
        ld      h,(hl)
        ld      l,a
        call    sb_dec16
rls_n:  pop     hl
        jr      rls_f
rls_w:  ld      a,(rl_err)      ; 앞서 쓰기에 실패했으면 그 오류 번호 (V1.4.43T)
        or      a
        jr      z,rls_we
        ld      hl,rl_t_werr
        call    sb_str
        ld      a,(rl_err)
        call    sb_dec
        xor     a
        ld      (rl_err),a
rls_we: call    rl_write        ; 곡 숫자를 먼저 한 번 쓰고 (V1.4.43T: 1초 표가 잘못돼도 이것은 남는다)
        call    rl_begin
        ld      hl,rl_t_rows
        call    sb_str
        ld      a,(row_n)
        call    sb_dec
        call    rl_rows         ; 1초 표 (V1.4.41T)
        call    rl_write
        call    rl_snap         ; [진단 V1.4.56T] 출력 큐가 처음 찼을 때의 상태
rls_zero:
        di                      ; 인터럽트가 같은 칸을 쓰므로 지우는 동안은 막는다
        ld      hl,rl_zero2
rz2:    ld      e,(hl)
        inc     hl
        ld      d,(hl)
        inc     hl
        ld      a,d
        or      e
        jr      z,rz1s
        xor     a
        ld      (de),a
        inc     de
        ld      (de),a
        jr      rz2
rz1s:   ld      hl,rl_zero1
rz1:    ld      e,(hl)
        inc     hl
        ld      d,(hl)
        inc     hl
        ld      a,d
        or      e
        jr      z,rz_x
        xor     a
        ld      (de),a
        jr      rz1
rz_x:   ei
        ret

; ---- [진단 V1.4.56T] 큐가 찼을 때의 상태를 로그에: 첫 상태 + 트랙 16줄 + 가장 최근(64번째마다) 상태 ----
;  줄 1 "SNAP1": 곡시간(프레임 4바이트, 작은 쪽부터) 머리 꼬리 + 큐 마지막 24바이트(맨 끝이 가장 최근)
;  "T":  PTR(2) END(2) RUN ST FPOS(4)   (모두 16진수, 2바이트 이상은 작은 쪽부터)
rl_t_sn1:   defb "SNAP1",0
rl_t_snt:   defb "  T",0
rl_t_sn2:   defb "SNAP2",0
rl_snap:
        ld      a,(snap_on)
        or      a
        ret     z
        call    rl_begin
        ld      hl,rl_t_sn1
        call    sb_str
        ld      hl,SNAP1
        ld      b,30
        call    rlk_l
        push    hl
        call    rl_write
        pop     hl
        ld      c,16
rsn_t:  push    bc
        push    hl
        call    rl_begin
        ld      hl,rl_t_snt
        call    sb_str
        pop     hl
        ld      b,10
        call    rlk_l
        push    hl
        call    rl_write
        pop     hl
        pop     bc
        dec     c
        jr      nz,rsn_t
        call    rl_begin
        ld      hl,rl_t_sn2
        call    sb_str
        ld      hl,SNAP2
        ld      b,30
        call    rlk_l
        jp      rl_write

; ---- ESC 로 끝낼 때: 맨 먼저 한 줄 (V1.4.43T) ----
runlog_bye:
        ld      a,1
        ld      (rl_bye),a
        call    rl_begin
        ld      hl,rl_t_esc
        call    sb_str
        jp      rl_write

; ---- DOS 가 프로그램을 강제로 끝낼 때(abort_cleanup): A = 오류, B = 둘째 오류.  곡 숫자도 남긴다 (V1.4.43T) ----
runlog_abort:
        push    af              ; 두 번째부터는 아무것도 안 한다: 로그를 쓰다 또 오류 -> 또 끝내기 -> ... 되풀이로 멈춤 (V1.4.50T)
        ld      a,(rl_ab_n)
        inc     a
        ld      (rl_ab_n),a
        dec     a
        jr      z,rla_go
        pop     af
        ret
rla_go: pop     af
        push    bc
        push    af
        call    rl_begin
        ld      hl,rl_t_abort
        call    sb_str
        pop     af
        push    af
        call    sb_dec
        ld      hl,rl_t_ab2
        call    sb_str
        pop     af
        pop     bc
        push    bc
        push    af
        ld      a,b
        call    sb_dec
        call    rl_write
        ld      a,(rl_bye)      ; ESC 길에서 이미 곡 숫자를 썼으면 다시 쓰지 않는다
        or      a
        call    z,runlog_song
        pop     af
        pop     bc
        ret
rl_bye: defb    0
rl_ab_n:defb    0               ; 끝내기 처리가 불린 횟수 (V1.4.50T)

; 글자를 LOGBUF 에 모으기 시작
rl_begin:
        ld      hl,LOGBUF
        ld      (sb_p),hl
        ret

; 줄을 끝내고(CR LF) 모은 글자를 파일 끝에 덧붙인다.  파일이 없으면 만든다
rl_write:
        ld      a,13
        call    sb_chr
        ld      a,10
        call    sb_chr
        ld      de,LOG_PATH
        xor     a               ; 읽기/쓰기
        ld      c,_OPEN
        call    BDOS
        or      a
        jr      z,rlw_end
        ld      de,LOG_PATH
        xor     a
        ld      b,a             ; 보통 파일
        ld      c,_CREATE
        call    BDOS
        or      a
        jr      nz,rlw_err      ; 만들지도 못하면 그만 (로그 때문에 멈추지 않는다)
        jr      rlw_go
rlw_end:push    bc
        ld      a,2             ; 파일 끝에서
        ld      de,0
        ld      hl,0
        ld      c,_SEEK
        call    BDOS
        pop     bc
rlw_go: push    bc
        ld      hl,(sb_p)
        ld      de,LOGBUF
        or      a
        sbc     hl,de           ; HL = 길이
        ld      c,_WRITE
        call    BDOS
        pop     bc
        or      a
        jr      z,rlw_c
        ld      (rl_err),a
rlw_c:  ld      c,_CLOSE
        call    BDOS
        or      a
        ret     z
rlw_err:ld      (rl_err),a      ; 다음 줄에 WERR 로 적는다
        ret
