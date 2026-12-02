#![no_std]
#![no_main]

use cortex_m_rt::entry;
use panic_halt as _;
use stm32f4xx_hal::pac;

// ==========================================
// KONFIGURACJA TESTU
// ==========================================

// true = S1..S4 stale LOW, niezaleznie od ustawien DShot.
const DIAGNOSTIC_ESC_LOW: bool = true;
// true = tylko startowa seria STOP, potem stale LOW do resetu STM32.
const DIAGNOSTIC_ARM_ONLY: bool = true;
// true = STOP kolejno na S1..S4 bez DMA burst; false = DMA burst na S1..S4.
const DIAGNOSTIC_DIRECT_STOP: bool = true;
const ENABLE_MOTOR_TEST: bool = false;

const STOP: u16 = 0;
const TEST_START_THROTTLE: u16 = 120;
const TEST_MAX_THROTTLE: u16 = 400;

const INIT_FRAMES: u32 = 5000; // 10 sekund
const RAMP_FRAMES: u32 = 2500; // 5 seconds at 500 Hz
const TEST_FRAMES: u32 = 1500; // 3 seconds at the final throttle
const PAUSE_FRAMES: u32 = 1500; // 3 seconds of STOP between test cycles
const MOTOR_COUNT: usize = 4;

const _: () = assert!(!(DIAGNOSTIC_ARM_ONLY || DIAGNOSTIC_DIRECT_STOP) || !ENABLE_MOTOR_TEST);

// STM32F411 HSI 16 MHz
const CPU_HZ: u32 = 16_000_000;

// DShot300 for SpeedyBee BLS 35A Mini V2, in TIM3 ticks at 16 MHz.
const BIT_TICKS: u32 = 53;
const HIGH_0: u16 = 20;
const HIGH_1: u16 = 40;

// ==========================================
// ADRESY REJESTROW
// ==========================================

const RCC: u32 = 0x4002_3800;
const GPIOA: u32 = 0x4002_0000;
const GPIOB: u32 = 0x4002_0400;
const GPIOC: u32 = 0x4002_0800;
const TIM3: u32 = 0x4000_0400;
const DMA1: u32 = 0x4002_6000;

// S1..S4, in TIM3 channel order.
const ESC_PINS: [(u32, u32); MOTOR_COUNT] = [(GPIOA, 6), (GPIOA, 7), (GPIOB, 0), (GPIOB, 1)];

// DMA1 Stream2 Channel5
const DMA_CR: u32 = DMA1 + 0x40;
const DMA_NDTR: u32 = DMA1 + 0x44;
const DMA_PAR: u32 = DMA1 + 0x48;
const DMA_M0AR: u32 = DMA1 + 0x4C;
const DMA_FCR: u32 = DMA1 + 0x54;

// DMA Stream2 flags
const DMA_TC: u32 = 1 << 21;

const DMA_ERRORS: u32 = (1 << 19) | (1 << 18) | (1 << 16);

const DMA_CLEAR: u32 = (1 << 21) | (1 << 20) | (1 << 19) | (1 << 18) | (1 << 16);

// ==========================================
// ODCZYT I ZAPIS REJESTROW
// ==========================================

#[inline(always)]
fn read(addr: u32) -> u32 {
    unsafe { core::ptr::read_volatile(addr as *const u32) }
}

#[inline(always)]
fn write(addr: u32, val: u32) {
    unsafe {
        core::ptr::write_volatile(addr as *mut u32, val);
    }
}

#[inline(always)]
fn modify(addr: u32, clear: u32, set: u32) {
    write(addr, (read(addr) & !clear) | set);
}

// ==========================================
// OPOZNIENIA
// ==========================================

fn cycles() -> u32 {
    cortex_m::peripheral::DWT::cycle_count()
}

fn delay_us(us: u32) {
    let start = cycles();
    let ticks = us * (CPU_HZ / 1_000_000);

    while cycles().wrapping_sub(start) < ticks {
        core::hint::spin_loop();
    }
}

// ==========================================
// DIODA PC13
// ==========================================

// LOW = LED ON
// HIGH = LED OFF

fn led(on: bool) {
    if on {
        write(GPIOC + 0x18, 1 << 29);
    } else {
        write(GPIOC + 0x18, 1 << 13);
    }
}

// ==========================================
// ZEGAR
// ==========================================

fn init_clock() {
    // Wlacz HSI
    modify(RCC + 0x00, 0, 1);

    while read(RCC + 0x00) & (1 << 1) == 0 {}

    // SYSCLK = HSI
    // AHB, APB1, APB2 = /1
    modify(RCC + 0x08, 0x0000_FCF3, 0);

    while read(RCC + 0x08) & (3 << 2) != 0 {}

    // GPIOA, GPIOB, GPIOC
    modify(RCC + 0x30, 0, (1 << 0) | (1 << 1) | (1 << 2));
    let _ = read(RCC + 0x30);
}

fn enable_dshot_clocks() {
    // DMA1, TIM3
    modify(RCC + 0x30, 0, 1 << 21);
    modify(RCC + 0x40, 0, 1 << 1);
    let _ = read(RCC + 0x40);
}

// ==========================================
// GPIO
// ==========================================

fn init_status_led() {
    // PC13 jako wyjscie
    modify(GPIOC + 0x00, 3 << 26, 1 << 26);

    // PC13 push-pull
    modify(GPIOC + 0x04, 1 << 13, 0);
    led(false);
}

fn set_pin_low(port: u32, pin: u32) {
    // Ustaw zatrzask LOW, zanim wlaczysz wyjscie push-pull.
    write(port + 0x18, 1 << (16 + pin));
    modify(port + 0x04, 1 << pin, 0);
    modify(port + 0x0C, 3 << (2 * pin), 0);
    modify(port + 0x00, 3 << (2 * pin), 1 << (2 * pin));
}

fn diagnostic_esc_low() -> ! {
    for (port, pin) in ESC_PINS {
        set_pin_low(port, pin);
    }

    // Stale swiatlo oznacza tryb diagnostyczny.
    init_status_led();
    led(true);

    loop {
        cortex_m::asm::wfi();
    }
}

fn init_gpio() {
    init_status_led();

    // ESC 1..4: PA6/TIM3_CH1, PA7/TIM3_CH2,
    // PB0/TIM3_CH3, PB1/TIM3_CH4. All use AF2.
    for (port, pin) in ESC_PINS {
        modify(port + 0x04, 1 << pin, 0);
        modify(port + 0x08, 3 << (2 * pin), 2 << (2 * pin));
        modify(port + 0x0C, 3 << (2 * pin), 0);
        modify(port + 0x20, 0xF << (4 * pin), 2 << (4 * pin));
        modify(port + 0x00, 3 << (2 * pin), 2 << (2 * pin));
    }
}

// ==========================================
// TIMER TIM3
// ==========================================

fn init_timer() {
    // Timer OFF
    write(TIM3 + 0x00, 0);

    // DMA requests OFF
    write(TIM3 + 0x0C, 0);

    // Prescaler = 0
    write(TIM3 + 0x28, 0);

    // Okres jednego bitu DShot
    write(TIM3 + 0x2C, BIT_TICKS - 1);

    // Start all four outputs LOW.
    for channel in 0..MOTOR_COUNT {
        write(TIM3 + 0x34 + 4 * channel as u32, 0);
    }

    // PWM mode 1 with preload on channels 1..4.
    let pwm_pair = (6 << 4) | (1 << 3) | (6 << 12) | (1 << 11);
    write(TIM3 + 0x18, pwm_pair);
    write(TIM3 + 0x1C, pwm_pair);

    // Enable all four outputs. In direct mode, only the current CCR gets data.
    write(TIM3 + 0x20, 0x1111);
    if DIAGNOSTIC_DIRECT_STOP {
        write(TIM3 + 0x48, 0);
    } else {
        // DMA burst starts at CCR1 (register index 13) and writes CCR1..CCR4.
        write(TIM3 + 0x48, 13 | (3 << 8));
    }

    // Auto-reload preload
    write(TIM3 + 0x00, 1 << 7);

    // Zaladuj rejestry
    write(TIM3 + 0x14, 1);

    // Wyczysc flagi
    write(TIM3 + 0x10, 0);
}

// ==========================================
// PAKIET DSHOT
// ==========================================

fn make_packet(throttle: u16) -> u16 {
    let payload = (throttle & 0x07FF) << 1;

    let mut data = payload;
    let mut crc = 0u16;

    for _ in 0..3 {
        crc ^= data & 0x0F;
        data >>= 4;
    }

    (payload << 4) | (crc & 0x0F)
}

fn pulse_width(packet: u16, bit: usize) -> u16 {
    if bit >= 16 {
        return 0;
    }

    if ((packet >> (15 - bit)) & 1) != 0 {
        HIGH_1
    } else {
        HIGH_0
    }
}

// ==========================================
// DMA STOP
// ==========================================

fn disable_dma() -> bool {
    modify(DMA_CR, 1, 0);

    let start = cycles();

    while read(DMA_CR) & 1 != 0 {
        if cycles().wrapping_sub(start) > CPU_HZ / 1000 {
            return false;
        }
    }

    true
}

// ==========================================
// AWARYJNE ZATRZYMANIE SYGNALU
// ==========================================

fn emergency_stop() {
    // DMA request OFF
    modify(TIM3 + 0x0C, 1 << 8, 0);

    // TIM3 OFF
    modify(TIM3 + 0x00, 1, 0);

    // DMA OFF
    modify(DMA_CR, 1, 0);

    // Set output latches LOW before switching all signal pins to GPIO.
    write(GPIOA + 0x18, (1 << 22) | (1 << 23));
    write(GPIOB + 0x18, (1 << 16) | (1 << 17));
    modify(GPIOA + 0x00, (3 << 12) | (3 << 14), (1 << 12) | (1 << 14));
    modify(GPIOB + 0x00, 3 | (3 << 2), 1 | (1 << 2));
}

fn error_loop() -> ! {
    emergency_stop();

    loop {
        led(true);
        delay_us(100_000);

        led(false);
        delay_us(100_000);
    }
}

// ==========================================
// TRANSMISJA DSHOT
// ==========================================

fn send_dshot(throttle: u16, direct_channel: Option<usize>) -> bool {
    let packet = make_packet(if direct_channel.is_some() {
        STOP
    } else {
        throttle
    });

    // Start with LOW in the active and preload registers. DMA supplies
    // all 16 bits followed by three LOW periods.

    const FRAME_SLOTS: usize = 19;
    let channel_count = if direct_channel.is_some() {
        1
    } else {
        MOTOR_COUNT
    };
    let mut buffer = [0u16; FRAME_SLOTS * MOTOR_COUNT];
    let frame = &mut buffer[..FRAME_SLOTS * channel_count];

    for (bit, channels) in frame.chunks_mut(channel_count).enumerate() {
        channels.fill(pulse_width(packet, bit));
    }

    // Timer i DMA request OFF
    modify(TIM3 + 0x00, 1, 0);
    modify(TIM3 + 0x0C, 1 << 8, 0);

    if !disable_dma() {
        return false;
    }

    // Wyczysc flagi Stream2
    write(DMA1 + 0x08, DMA_CLEAR);

    // CNT = 0
    write(TIM3 + 0x24, 0);

    // Keep the active compare value at zero throughout DMA setup.
    for channel in 0..MOTOR_COUNT {
        write(TIM3 + 0x34 + 4 * channel as u32, 0);
    }

    // Wymus update
    write(TIM3 + 0x14, 1);

    // Flagi timera
    write(TIM3 + 0x10, 0);

    if let Some(channel) = direct_channel {
        // One halfword per update, directly to the selected CCR, no FIFO.
        write(DMA_PAR, TIM3 + 0x34 + 4 * channel as u32);
        write(DMA_FCR, 0);
    } else {
        // Four halfwords per update through DMAR, using the FIFO.
        write(DMA_PAR, TIM3 + 0x4C);
        write(DMA_FCR, (1 << 2) | 3);
    }

    // DMA memory = buffer
    write(DMA_M0AR, frame.as_ptr() as u32);

    // Ilosc transferow
    write(DMA_NDTR, frame.len() as u32);

    // Channel 5
    // High priority
    // Halfword -> Halfword
    // Memory increment
    // Memory -> Peripheral
    write(
        DMA_CR,
        (5 << 25) | (2 << 16) | (1 << 13) | (1 << 11) | (1 << 10) | (1 << 6),
    );

    core::sync::atomic::compiler_fence(core::sync::atomic::Ordering::SeqCst);

    // DMA ON
    modify(DMA_CR, 0, 1);

    // TIM3 update DMA request
    modify(TIM3 + 0x0C, 0, 1 << 8);

    // Start timer
    write(TIM3 + 0x24, 0);
    modify(TIM3 + 0x00, 0, 1);

    let start = cycles();

    // Timeout 300 us
    let timeout = CPU_HZ / 1_000_000 * 300;

    loop {
        let status = read(DMA1);

        // Transfer error
        if status & DMA_ERRORS != 0 {
            emergency_stop();
            return false;
        }

        // Transfer complete
        if status & DMA_TC != 0 {
            break;
        }

        if cycles().wrapping_sub(start) > timeout {
            emergency_stop();
            return false;
        }
    }

    // DMA completion means the third trailing zero reached the preload;
    // the active compare value is already zero. Allow two full periods
    // before stopping, measured from completion rather than timer startup.
    delay_us((2 * BIT_TICKS).div_ceil(CPU_HZ / 1_000_000));

    // Wylacz TIM3 DMA request
    modify(TIM3 + 0x0C, 1 << 8, 0);

    // Zatrzymaj timer
    modify(TIM3 + 0x00, 1, 0);

    if !disable_dma() {
        emergency_stop();
        return false;
    }

    // Przygotuj LOW
    for channel in 0..MOTOR_COUNT {
        write(TIM3 + 0x34 + 4 * channel as u32, 0);
    }
    write(TIM3 + 0x14, 1);

    core::sync::atomic::compiler_fence(core::sync::atomic::Ordering::SeqCst);

    true
}

// ==========================================
// WYSYLANIE WIELU RAMEK
// ==========================================

fn send_for(throttle: u16, frames: u32, blink: bool) -> bool {
    for i in 0..frames {
        let start = cycles();

        if blink && i % 250 == 0 {
            led((i / 250) % 2 == 0);
        }

        if DIAGNOSTIC_DIRECT_STOP {
            // Keep one 2 ms window for all four frames, not one window per pin.
            for channel in 0..MOTOR_COUNT {
                if !send_dshot(STOP, Some(channel)) {
                    return false;
                }
            }
        } else if !send_dshot(throttle, None) {
            return false;
        }

        // 500 ramek na sekunde
        while cycles().wrapping_sub(start) < CPU_HZ / 500 {
            core::hint::spin_loop();
        }
    }

    true
}

// ==========================================
// MAIN
// ==========================================

#[entry]
fn main() -> ! {
    let _dp = pac::Peripherals::take().unwrap();

    let mut cp = cortex_m::peripheral::Peripherals::take().unwrap();

    init_clock();

    if DIAGNOSTIC_ESC_LOW {
        diagnostic_esc_low();
    }

    enable_dshot_clocks();

    // Licznik cykli DWT
    cp.DCB.enable_trace();
    cp.DWT.enable_cycle_counter();

    init_timer();
    init_gpio();

    // Sygnal uruchomienia programu
    led(true);
    delay_us(500_000);

    led(false);
    delay_us(500_000);

    // ======================================
    // ETAP 1 - 10 sekund STOP
    // ======================================

    if !send_for(STOP, INIT_FRAMES, true) {
        error_loop();
    }

    if DIAGNOSTIC_ARM_ONLY {
        // send_for leaves TIM3 and DMA stopped; hold the pins LOW as GPIO.
        diagnostic_esc_low();
    }

    // ======================================
    // STAGE 2 - repeat the same test on all four motors simultaneously
    // ======================================

    if ENABLE_MOTOR_TEST {
        loop {
            led(true);

            // All motors receive the same throttle.
            for frame in 0..RAMP_FRAMES {
                let throttle = TEST_START_THROTTLE
                    + ((TEST_MAX_THROTTLE - TEST_START_THROTTLE) as u32 * frame / (RAMP_FRAMES - 1))
                        as u16;

                if !send_for(throttle, 1, false) {
                    error_loop();
                }
            }

            if !send_for(TEST_MAX_THROTTLE, TEST_FRAMES, false) {
                error_loop();
            }

            if !send_for(STOP, PAUSE_FRAMES, true) {
                error_loop();
            }
        }
    }

    // ======================================
    // ETAP 3 - STOP na stale
    // ======================================

    loop {
        if !send_for(STOP, 2500, true) {
            error_loop();
        }
    }
}
