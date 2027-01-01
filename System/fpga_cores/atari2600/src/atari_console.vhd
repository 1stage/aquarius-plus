-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.joystick_rom.all;

entity atari_console is
    port (
        clk : in std_logic;
        reset : in std_logic;
        pause : in std_logic;
        joystick : in std_logic_vector(4 downto 0);
        joystick_two : in std_logic_vector(4 downto 0) := "11111";
        console_switches : in std_logic_vector(7 downto 0);
        sram_active : in std_logic;
        cart_mode : in std_logic_vector(3 downto 0);
        cart_paddle : in std_logic := '0';
        cart_night_driver : in std_logic := '0';
        paddle_disc : in std_logic_vector(4 downto 3) := "11";
        cart_last_bank : in std_logic_vector(3 downto 0);
        cart_slot : in std_logic;
        sram_address : out std_logic_vector(14 downto 0);
        sram_data : in std_logic_vector(7 downto 0);
        sram_read_ram : out std_logic;
        ram_write : out std_logic;
        ram_write_slot : out std_logic;
        ram_write_address : out std_logic_vector(10 downto 0);
        ram_write_data : out std_logic_vector(7 downto 0);
        color_index : out std_logic_vector(6 downto 0);
        hblank : out std_logic;
        vblank : out std_logic;
        vsync : out std_logic;
        audio_sample : out std_logic_vector(4 downto 0)
    );
end entity;

architecture rtl of atari_console is
    signal core_reset : std_logic := '1';
    signal cpu_pause : std_logic;
    signal cpu_enable, cpu_cycle, cpu_read : std_logic;
    signal cpu_address : std_logic_vector(12 downto 0);
    signal cpu_data, previous_bus : std_logic_vector(7 downto 0) := (others => '0');
    signal port_a : std_logic_vector(7 downto 0);
    signal frame_sync, previous_frame_sync, driving_enabled : std_logic := '0';
    signal driving_port_a : std_logic_vector(7 downto 0);
    type driving_inputs_t is array (0 to 1) of std_logic_vector(4 downto 3);
    signal driving_inputs : driving_inputs_t;
    -- Use the Windows cartridge calibrations expressed in TIA scanlines.
    constant paddle_step : natural := 3;
    signal paddle_min, paddle_center, paddle_max : unsigned(7 downto 0);
    signal paddle_position : unsigned(7 downto 0) := to_unsigned(100, 8);
    signal paddle_remaining : unsigned(7 downto 0) := (others => '0');
    signal line_blank, previous_line_blank : std_logic := '0';
    signal paddle_enabled, paddle_dump, paddle_read, trigger_one : std_logic;
    signal paddle_previous, paddle_pending, paddle_direction : std_logic_vector(4 downto 3) := "11";
    signal rom_data : std_logic_vector(7 downto 0);
    signal tone0, tone1 : std_logic;
    signal volume0, volume1 : std_logic_vector(3 downto 0);
    signal channel0, channel1 : unsigned(4 downto 0);
    signal mixed_sample : std_logic_vector(4 downto 0) := (others => '0');
    signal mapper_reset, read_port, write_port : std_logic;
    signal rom_address : std_logic_vector(14 downto 0);
    signal ram_address : std_logic_vector(10 downto 0);
    signal ram_write_event : std_logic := '0';
    signal dpc_reset, dpc_register, dpc_display : std_logic;
    signal dpc_address : std_logic_vector(14 downto 0);
    signal dpc_data : std_logic_vector(7 downto 0);
begin
    mapper_reset <= reset or core_reset or not sram_active;
    mapper : entity work.atari_cart_map
        port map (
            clk => clk, reset => mapper_reset, cpu_cycle => cpu_cycle, cpu_read => cpu_read,
            mode => cart_mode, last_bank => cart_last_bank, address => cpu_address,
            cpu_data => cpu_data, rom_address => rom_address,
            ram_address => ram_address, ram_read_port => read_port, ram_write_port => write_port
        );
    dpc_reset <= mapper_reset when cart_mode = x"F" else '1';
    dpc : entity work.atari_dpc
        port map (
            clk => clk, reset => dpc_reset, pause => pause, cpu_cycle => cpu_cycle, cpu_read => cpu_read,
            address => cpu_address, write_data => cpu_data, display_data => sram_data,
            register_read => dpc_register, display_read => dpc_display,
            display_address => dpc_address, read_data => dpc_data
        );

    process (clk) is
    begin
        if rising_edge(clk) then
            if cpu_enable = '1' then
                core_reset <= reset;
            end if;
            if reset = '1' or core_reset = '1' then
                previous_bus <= (others => '0');
            elsif cpu_cycle = '1' then
                previous_bus <= cpu_data;
                -- Like Superchip hardware, a read from the write port stores
                -- the value previously driven on the bus.
                if sram_active = '1' and write_port = '1' then
                    ram_write_address <= ram_address;
                    ram_write_slot <= cart_slot;
                    if cpu_read = '1' then
                        ram_write_data <= previous_bus;
                    else
                        ram_write_data <= cpu_data;
                    end if;
                    ram_write_event <= not ram_write_event;
                end if;
            end if;
            if sram_active = '1' then
                if dpc_reset = '0' and dpc_register = '1' then
                    rom_data <= dpc_data;
                elsif write_port = '1' then
                    rom_data <= previous_bus;
                else
                    rom_data <= sram_data;
                end if;
            else
                rom_data <= cartridge(to_integer(unsigned(cpu_address(11 downto 0))));
            end if;
            if reset = '1' or core_reset = '1' then
                mixed_sample <= (others => '0');
            else
                mixed_sample <= std_logic_vector(channel0 + channel1);
            end if;
        end if;
    end process;

    sram_address <= dpc_address when dpc_reset = '0' and dpc_display = '1' else
                    "0000" & ram_address when read_port = '1' else rom_address;
    sram_read_ram <= sram_active and read_port;
    ram_write <= ram_write_event;

    -- Mode 7 has the flat 2 KiB layout and two rotary driving controllers.
    driving_enabled <= '1' when sram_active = '1' and cart_mode = x"7" else '0';
    driving_inputs(0) <= joystick(4 downto 3);
    driving_inputs(1) <= joystick_two(4 downto 3);
    vsync <= frame_sync;
    hblank <= line_blank;

    process (clk) is
    begin
        if rising_edge(clk) then
            previous_frame_sync <= frame_sync;
            previous_line_blank <= line_blank;
        end if;
    end process;

    driving_ports : for port_index in 0 to 1 generate
        signal phase, repeat_frames : unsigned(1 downto 0) := "00";
        signal last_direction : std_logic_vector(4 downto 3) := "11";
        signal direction : std_logic_vector(4 downto 3);
    begin
        direction <= driving_inputs(port_index);
        process (clk) is
        begin
            if rising_edge(clk) then
                if reset = '1' or driving_enabled = '0' then
                    phase <= "00";
                    repeat_frames <= "00";
                    last_direction <= "11";
                elsif pause = '0' and frame_sync = '1' and previous_frame_sync = '0' then
                    last_direction <= direction;
                    if direction(4) = direction(3) then
                        repeat_frames <= "00";
                    elsif direction /= last_direction or repeat_frames = "00" then
                        repeat_frames <= "11";
                        if direction(4) = '0' then
                            phase <= phase + 1;
                        else
                            phase <= phase - 1;
                        end if;
                    else
                        repeat_frames <= repeat_frames - 1;
                    end if;
                end if;
            end if;
        end process;
        -- The two rotary phases run on SWCHA pins 1 and 2. Fire stays on INPT4/5.
        driving_port_a(7 - port_index * 4 downto 4 - port_index * 4) <=
            "11" & not (phase(1) xor phase(0)) & not phase(1);
    end generate;

    paddle_enabled <= sram_active and cart_paddle;
    paddle_min <= to_unsigned(81, 8) when cart_night_driver = '1' else to_unsigned(45, 8);
    paddle_center <= to_unsigned(137, 8) when cart_night_driver = '1' else to_unsigned(100, 8);
    paddle_max <= to_unsigned(191, 8) when cart_night_driver = '1' else to_unsigned(167, 8);
    paddle_direction <= paddle_pending when joystick(4 downto 3) = "11" else joystick(4 downto 3);
    process (clk) is
    begin
        if rising_edge(clk) then
            if reset = '1' or paddle_enabled = '0' then
                paddle_position <= paddle_center;
                paddle_remaining <= (others => '0');
            elsif pause = '0' then
                if frame_sync = '1' and previous_frame_sync = '0' and paddle_direction(4) /= paddle_direction(3) then
                    -- Moving left increases the emulated resistance.
                    if paddle_direction(3) = '0' then
                        if paddle_position > paddle_max - paddle_step then
                            paddle_position <= paddle_max;
                        else
                            paddle_position <= paddle_position + paddle_step;
                        end if;
                    elsif paddle_position < paddle_min + paddle_step then
                        paddle_position <= paddle_min;
                    else
                        paddle_position <= paddle_position - paddle_step;
                    end if;
                end if;
                -- VBLANK bit 7 holds the capacitor discharged. Once released,
                -- delay the first paddle's INPT0 response by its current setting.
                if paddle_dump = '1' then
                    paddle_remaining <= paddle_position;
                elsif line_blank = '1' and previous_line_blank = '0' and paddle_remaining /= 0 then
                    paddle_remaining <= paddle_remaining - 1;
                end if;
            end if;
        end if;
    end process;
    process (clk) is
    begin
        if rising_edge(clk) then
            paddle_previous <= paddle_disc;
            -- Remember a brief wired-disc press until the next frame. A held direction
            -- takes the normal frame steps and leaves no extra step on release.
            if reset = '1' or paddle_enabled = '0' or pause = '1' or
               (frame_sync = '1' and previous_frame_sync = '0') then
                paddle_pending <= "11";
            elsif paddle_disc /= paddle_previous and paddle_disc /= "11" then
                paddle_pending <= paddle_disc;
            end if;
        end if;
    end process;
    paddle_read <= '1' when paddle_enabled = '0' or (paddle_dump = '0' and paddle_remaining = 0) else '0';
    trigger_one <= '1' when paddle_enabled = '1' else joystick(0);
    port_a <= driving_port_a when driving_enabled = '1' else
              joystick(0) & "111" & joystick_two(4 downto 1) when paddle_enabled = '1' else
              joystick(4 downto 1) & joystick_two(4 downto 1);
    cpu_pause <= pause and not core_reset;
    channel0 <= unsigned('0' & volume0) when tone0 = '1' else (others => '0');
    channel1 <= unsigned('0' & volume1) when tone1 = '1' else (others => '0');
    audio_sample <= mixed_sample;

    console : entity work.A2601
        port map (
            clk => clk, vid_clk => clk, rst => core_reset, pause => cpu_pause,
            a => cpu_address, cart_data => rom_data, pa => port_a, pb => console_switches,
            cart_cycle => cpu_cycle, cart_read => cpu_read, cart_bus_data => cpu_data,
            inpt0 => paddle_read, inpt1 => '1', inpt2 => '1', inpt3 => '1',
            inpt4 => trigger_one, inpt5 => joystick_two(0), inpt03_chg => paddle_dump,
            colu => color_index, hblank => line_blank, vblank => vblank, vsyn => frame_sync,
            hsyn => open, csyn => open, rgbx2 => open,
            au0 => tone0, au1 => tone1, av0 => volume0, av1 => volume1,
            ph0_out => open, ph0_en_out => cpu_enable, ph2_out => open, ph2_en_out => open,
            pal => '0', decomb => '0'
        );
end architecture;
