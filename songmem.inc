; ============================================================
; 만든이: KimTaeWoo
; 도와준이: Lee.J.H
;  songmem.inc - 곡 파일을 통째로 매퍼 RAM 에 올려 두기 (V1.4.36T)
;
;  왜: 예전(V1.2.0~V1.4.35)에는 연주 중에도 트랙 창이 비면 디스크에서 읽었다(dos_pread).
;      디스크 읽기가 늦으면(실기 / X86MSX 가상 하드) 창이 비어 음이 밀리고 튀었다.
;  어떻게: 곡을 열 때 파일 전체를 매퍼 RAM 조각(16KB)들에 읽어 둔다.  트랙 창은 그대로 두고,
;      창을 채우는 곳(smf.inc 의 song_pread)만 디스크 대신 이 메모리에서 복사한다.
;      -> 곡을 연 뒤에는 디스크를 읽지 않는다.
;  안 될 때: 매퍼가 없거나, 곡이 SMEM_SEG_MAX 조각보다 크거나, 빈 조각이 모자라면
;      smem_on = 0 으로 두고 예전처럼 디스크에서 읽는다 (다른 동작은 V1.4.35 와 같다).
;
;  주의: 메모리 조각은 4000h~7FFFh(페이지 1)에 잠깐 끼워서 읽고 쓴다.  그래서 이 파일의 코드와 자료는
;      반드시 4000h 아래에 있어야 한다 (아래 IF 가 확인).  복사 상대(TBUF)는 8000h 위라 괜찮다.
;      인터럽트 엔진은 8000h 위의 코드/자료만 쓰므로, 페이지 1 이 바뀐 동안 인터럽트가 와도 된다.
;  매퍼 루틴: MSX-DOS2 확장 BIOS (EXTBIO, D=4 E=2) 의 표.  ALL_SEG +00h, FRE_SEG +03h, PUT_P1 +1Eh, GET_P1 +21h
; ============================================================
HOKVLD  equ     0FB20h          ; 0번 비트 = 확장 BIOS 있음
EXTBIO  equ     0FFCAh
SMEM_SEG_MAX equ 32             ; 최대 32 조각 x 16KB = 512KB 까지 메모리에 올린다
SMEM_CHUNK   equ 2000h          ; 올릴 때 한 번에 읽는 양 (TBUF 8KB 를 잠깐 빌린다)

; smem_why: 0 = 메모리에 있음, 1 = 매퍼 루틴 없음, 2 = 곡이 너무 큼, 3 = 빈 조각 모자람, 4 = 읽기 오류, 5 = 아직 곡 없음
smem_on:    defb 0              ; 1 = 지금 곡이 메모리에 통째로 있다 (song_pread 가 메모리에서 읽는다)
smem_why:   defb 5
smem_nseg:  defb 0              ; 받아 둔 조각 수
smem_size:  defs 4,0            ; 메모리에 올린 곡 크기 (바이트)
smem_seg:   defs SMEM_SEG_MAX,0 ; 조각 번호 표
smem_sp:    defw 0              ; 올릴 때: 지금 조각 번호 자리
smem_pos:   defs 4,0            ; 올릴 때: 파일 위치
smem_rp:    defs 4,0            ; 읽을 때: 파일 위치
smem_dst:   defw 0
smem_cnt:   defw 0
smem_tot:   defw 0
smem_chunk: defw 0
smem_tseg:  defb 0
smem_p1:    defb 0              ; 원래 페이지 1 조각
mp_ok:      defb 0              ; 1 = 매퍼 루틴 주소를 얻었다
smem_part:  defb 0              ; 1 = 곡의 앞부분만 메모리에 있다 (빈 조각이 모자라서, V1.4.53).  뒷부분은 song_pread 가 디스크에서 읽는다
        IF TESTMODE
smem_need:  defb 0              ; [테스트모드] 곡이 필요한 조각 수
smem_got:   defb 0              ; [테스트모드] 빈 조각이 모자랐을 때 그때까지 받은 조각 수
        ENDIF

; 매퍼 루틴으로 건너가는 자리 (smem_init 이 주소를 고쳐 쓴다)
mp_all:     jp  0
mp_fre:     jp  0
mp_put1:    jp  0
mp_get1:    jp  0

; ---- 시작 때 한 번: 매퍼 루틴 주소 얻기 ----
smem_init:
        xor     a
        ld      (mp_ok),a
        ld      a,(HOKVLD)
        rrca
        ret     nc              ; 확장 BIOS 없음
        ld      hl,0
        xor     a
        ld      de,0402h        ; 매퍼 지원 루틴 표 주소 -> HL
        call    EXTBIO
        ld      a,h
        or      l
        ret     z
        ld      (mp_all+1),hl
        ld      de,03h
        add     hl,de
        ld      (mp_fre+1),hl
        ld      de,1Eh-03h
        add     hl,de
        ld      (mp_put1+1),hl
        ld      de,03h
        add     hl,de
        ld      (mp_get1+1),hl
        ld      a,1
        ld      (mp_ok),a
        ret

; ---- 받아 둔 조각을 모두 돌려준다 (smem_on = 0) ----
smem_free:
        xor     a
        ld      (smem_on),a
        ld      (smem_part),a
        ld      a,(smem_nseg)
        or      a
        ret     z
        ld      b,a
        ld      hl,smem_seg
sfr_l:  push    bc
        push    hl
        ld      a,(hl)
        ld      b,0             ; 주 매퍼
        call    mp_fre
        pop     hl
        pop     bc
        inc     hl
        djnz    sfr_l
        xor     a
        ld      (smem_nseg),a
        ret

; ---- 곡 파일(file_handle)을 통째로 메모리에 올린다.  실패해도 오류가 아니다 (smem_on = 0, 디스크 방식) ----
smem_load:
        call    smem_free
        ld      a,1
        ld      (smem_why),a
        ld      a,(mp_ok)
        or      a
        ret     z
        ld      a,(file_handle) ; 파일 크기 = 끝으로 _SEEK 한 위치
        ld      b,a
        ld      a,2
        ld      hl,0
        ld      de,0
        ld      c,_SEEK
        call    BDOS
        push    af
        push    de
        push    hl
        call    dp_forget_position      ; 파일 위치를 옮겼으니 다음 dos_pread 는 반드시 _SEEK 한다
        pop     hl
        pop     de
        pop     af
        or      a
        jp      nz,sl_rderr
        ld      (smem_size),hl
        ld      (smem_size+2),de
        ld      a,d
        or      a
        jp      nz,sl_big
        ld      a,e
        cp      SMEM_SEG_MAX/4  ; 64KB 단위로 비교 (32 조각 = 512KB = 8 x 64KB)
        jp      nc,sl_big
        ld      a,h             ; 조각 수 = 올림(크기 / 16KB)
        rlca
        rlca
        and     3
        ld      c,a
        ld      a,e
        add     a,a
        add     a,a
        or      c
        ld      c,a
        ld      a,h
        and     3Fh
        or      l
        jr      z,sl_n
        inc     c
sl_n:   ld      a,c
        IF TESTMODE
        ld      (smem_need),a   ; [테스트모드] 곡이 필요한 조각 수 (V1.4.53T 진단)
        ENDIF
        or      a
        jp      z,sl_rderr      ; 0 바이트 파일
        cp      SMEM_SEG_MAX+1
        jp      nc,sl_big
        ld      b,c
        ld      hl,smem_seg
sl_al:  push    bc
        push    hl
        xor     a               ; 사용자 조각 (프로그램이 끝나면 DOS 도 돌려받는다)
        ld      b,a             ; 주 매퍼에서
        call    mp_all
        pop     hl
        pop     bc
        jp      c,sl_nomem
        ld      (hl),a
        inc     hl
        ld      a,(smem_nseg)
        inc     a
        ld      (smem_nseg),a
        djnz    sl_al
        ; ---- 읽기: TBUF 로 8KB 씩 읽어 조각으로 옮긴다 ----
sl_go:  call    trk_table_clear ; 트랙 칸을 비워 둔다: TBUF 를 빌리는 동안 선읽기가 창을 건드리지 않게
        ld      hl,0
        ld      (smem_pos),hl
        ld      (smem_pos+2),hl
        ld      hl,smem_seg
        ld      (smem_sp),hl
        ld      hl,4000h
        ld      (smem_dst),hl
sl_rd:  ld      hl,smem_pos
        ld      de,TBUF
        ld      bc,SMEM_CHUNK
        call    dos_pread
        jp      c,sl_rderr
        ld      a,b
        or      c
        jr      z,sl_done
        ld      (smem_cnt),bc
        ld      hl,(smem_sp)
        ld      a,(hl)
        ld      de,(smem_dst)
        ld      hl,TBUF
        call    smem_ldir
        ld      bc,(smem_cnt)
        ld      hl,(smem_pos)
        add     hl,bc
        ld      (smem_pos),hl
        jr      nc,sl_pc
        ld      hl,(smem_pos+2)
        inc     hl
        ld      (smem_pos+2),hl
sl_pc:  ld      hl,(smem_cnt)
        ld      de,SMEM_CHUNK
        or      a
        sbc     hl,de
        jr      c,sl_done       ; 덜 읽혔다 = 파일 끝
        ld      hl,(smem_dst)
        add     hl,de
        ld      a,h
        cp      80h
        jr      c,sl_same
        ld      hl,(smem_sp)    ; 이 조각이 찼다: 다음 조각
        inc     hl
        ld      (smem_sp),hl
        ld      de,smem_seg
        or      a
        sbc     hl,de           ; HL = 다음 조각 차례
        ld      a,(smem_nseg)
        cp      l
        jr      z,sl_done       ; 받은 조각을 다 채웠다 (크기만큼 다 읽음)
        ld      hl,4000h
sl_same:ld      (smem_dst),hl
        jr      sl_rd
sl_done:ld      hl,(smem_pos)   ; 실제로 올린 양을 곡 크기로
        ld      (smem_size),hl
        ld      hl,(smem_pos+2)
        ld      (smem_size+2),hl
        call    dp_forget_position
        xor     a
        ld      (smem_why),a
        inc     a
        ld      (smem_on),a
        ret
sl_big: ld      a,2
        jr      sl_fail
sl_nomem:
        IF TESTMODE
        ld      a,(smem_nseg)
        ld      (smem_got),a    ; [테스트모드] 모자라기 전에 받은 조각 수 (V1.4.53T 진단)
        ENDIF
        ; V1.4.53: 모자라도 받은 만큼은 쓴다.  곡의 앞부분만 메모리에 두고 나머지는 디스크에서 읽는다
        ;  (디스크 읽기가 줄수록 재생 중 인터럽트가 덜 끊긴다).  DOS 가 쓸 조각 하나는 남겨 둔다
        ld      a,(smem_nseg)
        cp      3
        jr      c,sl_nomem_x    ; 2 조각 이하면 얻는 것이 적다: 예전처럼 디스크 방식
        dec     a
        ld      (smem_nseg),a   ; 마지막 조각은 돌려준다 (아래)
        ld      e,a
        ld      d,0
        ld      hl,smem_seg
        add     hl,de
        ld      a,(hl)
        ld      b,0             ; 주 매퍼
        call    mp_fre
        ld      a,1
        ld      (smem_part),a
        jp      sl_go
sl_nomem_x:
        ld      a,3
        jr      sl_fail
sl_rderr:
        ld      a,4
sl_fail:ld      (smem_why),a
        call    dp_forget_position
        jp      smem_free       ; 받은 조각은 돌려주고 디스크 방식으로

; ---- A = 조각 번호, 페이지 1 에 끼운 채 HL -> DE 로 BC 바이트 (LDIR).  끝나면 원래 조각으로.  DE/HL 은 다음 자리, IX 보존 ----
smem_ldir:
        push    ix
        push    hl
        push    de
        push    bc
        ld      (smem_tseg),a
        call    mp_get1
        ld      (smem_p1),a
        ld      a,(smem_tseg)
        call    mp_put1
        pop     bc
        pop     de
        pop     hl
        ldir
        ld      a,(smem_p1)
        call    mp_put1
        pop     ix
        ret

; ---- dos_pread 와 같은 약속으로 메모리에서 읽는다 (song_pread 가 부른다, 메인 쪽에서만) ----
; HL = 4바이트 파일 위치가 든 곳, DE = 버퍼(8000h 위), BC = 읽을 바이트 -> BC = 읽은 바이트, Carry = 0.  IX 보존
smem_pread:
        ld      (smem_dst),de
        ld      de,smem_rp
        push    bc
        ld      bc,4
        ldir
        pop     bc
        ld      hl,(smem_size)  ; 남은 양 = 크기 - 위치
        ld      de,(smem_rp)
        or      a
        sbc     hl,de
        push    hl
        ld      hl,(smem_size+2)
        ld      de,(smem_rp+2)
        sbc     hl,de
        pop     de              ; HL:DE = 남은 양
        jp      c,smp_zero      ; 위치가 파일 끝 뒤
        ld      a,h
        or      l
        jr      nz,smp_cnt      ; 64KB 이상 남았다: BC 그대로
        ld      h,b
        ld      l,c
        or      a
        sbc     hl,de
        jr      c,smp_cnt       ; BC < 남은 양
        ld      b,d
        ld      c,e             ; BC = 남은 양 (0 일 수 있다)
smp_cnt:ld      (smem_tot),bc
        ld      (smem_cnt),bc
smp_l:  ld      bc,(smem_cnt)
        ld      a,b
        or      c
        jr      z,smp_done
        ld      a,(smem_rp+1)   ; 조각 차례 = 위치 >> 14
        rlca
        rlca
        and     3
        ld      e,a
        ld      a,(smem_rp+2)
        add     a,a
        add     a,a
        or      e
        ld      hl,smem_nseg
        cp      (hl)
        jr      nc,smp_done     ; 받은 조각 밖 (있을 수 없지만 안전하게 멈춘다)
        ld      e,a
        ld      d,0
        ld      hl,smem_seg
        add     hl,de
        ld      a,(hl)
        ld      (smem_tseg),a
        ld      hl,(smem_rp)    ; 조각 안 자리 = 위치 AND 3FFFh
        ld      a,h
        and     3Fh
        ld      h,a
        push    hl
        ex      de,hl
        ld      hl,4000h
        or      a
        sbc     hl,de           ; HL = 이 조각에 남은 바이트
        push    hl
        or      a
        sbc     hl,bc
        pop     hl
        jr      nc,smp_c        ; 이 조각 안에서 다 된다
        ld      b,h
        ld      c,l             ; 조각 끝까지만
smp_c:  ld      (smem_chunk),bc
        pop     hl
        ld      de,4000h
        add     hl,de           ; HL = 4000h + 조각 안 자리
        ld      de,(smem_dst)
        ld      a,(smem_tseg)
        call    smem_ldir
        ld      (smem_dst),de
        ld      bc,(smem_chunk)
        ld      hl,(smem_rp)
        add     hl,bc
        ld      (smem_rp),hl
        jr      nc,smp_nc
        ld      hl,(smem_rp+2)
        inc     hl
        ld      (smem_rp+2),hl
smp_nc: ld      hl,(smem_cnt)
        or      a
        sbc     hl,bc
        ld      (smem_cnt),hl
        jr      smp_l
smp_done:
        ld      hl,(smem_tot)
        ld      de,(smem_cnt)
        or      a
        sbc     hl,de
        ld      b,h
        ld      c,l             ; BC = 실제로 옮긴 바이트
        or      a
        ret
smp_zero:
        ld      bc,0
        or      a
        ret

        IF TESTMODE
; ---- [테스트모드] 제목 줄에 곡 자료가 어디서 오는지 보인다: "MEM 07SEG" = 메모리, "DISK ..." = 예전 디스크 방식 ----
smem_buf:   defs 12,0
smem_t_why: defw smem_t1,smem_t2,smem_t3,smem_t4,smem_t5
smem_t1:    defb "DISK NOMAP",0
smem_t2:    defb "DISK BIG",0
smem_t3:    defb "DISK NOSEG",0
smem_t4:    defb "DISK RDERR",0
smem_t5:    defb 0
smem_show:
        ld      a,(smem_why)
        or      a
        jr      z,ss_mem
        cp      6
        ret     nc
        dec     a
        add     a,a
        ld      e,a
        ld      d,0
        ld      hl,smem_t_why
        add     hl,de
        ld      a,(hl)
        inc     hl
        ld      h,(hl)
        ld      l,a
        jr      ss_put
ss_mem: ld      hl,smem_buf
        ld      (hl),'M'
        inc     hl
        ld      (hl),'E'
        inc     hl
        ld      (hl),'M'
        inc     hl
        ld      (hl),' '
        inc     hl
        ld      a,(smem_nseg)
        ld      c,'0'-1
ss_10:  inc     c
        sub     10
        jr      nc,ss_10
        add     a,10+'0'
        ld      (hl),c
        inc     hl
        ld      (hl),a
        inc     hl
        ld      (hl),'S'
        inc     hl
        ld      (hl),'E'
        inc     hl
        ld      (hl),'G'
        inc     hl
        ld      (hl),0
        ld      hl,smem_buf
ss_put:
        TXTD    170,1,90,C_YEL,C_BLU,0
        ret
        ENDIF

smem_end:
        IF smem_end > 3F00h
        defw    1/0             ; 페이지 1(4000h~) 에 걸리면 조각을 끼울 때 이 코드가 사라진다: 빌드를 멈춘다
        ENDIF
