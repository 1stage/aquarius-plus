-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity atari_dpc is
    port (
        clk, reset, pause, cpu_cycle, cpu_read : in std_logic;
        address : in std_logic_vector(12 downto 0);
        write_data, display_data : in std_logic_vector(7 downto 0);
        register_read, display_read : out std_logic;
        display_address : out std_logic_vector(14 downto 0);
        read_data : out std_logic_vector(7 downto 0)
    );
end entity;

architecture rtl of atari_dpc is
    type count_array is array (5 to 7) of unsigned(10 downto 0);
    type byte_array is array (5 to 7) of unsigned(7 downto 0);
    signal count : count_array;
    signal top, bottom : byte_array;
    signal flag : std_logic_vector(5 to 7);
    -- Fetchers 0 to 4 only change on a CPU access. Their packed state fits
    -- in one distributed register file with one read and one write address.
    type fetcher_ram is array (0 to 7) of std_logic_vector(27 downto 0);
    signal data_fetchers : fetcher_ram;
    attribute ram_style : string;
    attribute ram_style of data_fetchers : signal is "distributed";
    signal initialized : std_logic_vector(0 to 7);
    signal data_state, data_update : std_logic_vector(27 downto 0);
    signal update_data : std_logic;
    signal music : std_logic_vector(5 to 7);
    signal random, next_random : std_logic_vector(7 downto 0);
    signal divider : unsigned(7 downto 0);
    signal tick, selected, read_window, write_window, read_flag : std_logic;
    signal fetcher : natural range 0 to 7;
    signal function_code : std_logic_vector(2 downto 0);
    signal current_count : unsigned(10 downto 0);
    signal current_top, current_bottom : unsigned(7 downto 0);
    signal current_music, current_flag : std_logic;
    signal voices : std_logic_vector(2 downto 0);
    signal amplitude : std_logic_vector(3 downto 0);
begin
    -- The cartridge's roughly 20 kHz oscillator continues during WSYNC.
    -- 179 NTSC TIA clocks give 19,997 Hz. Pause only when the selector
    -- suspends the complete cartridge, so a rejected load can resume it.
    tick <= '1' when divider = 178 and pause = '0' else '0';
    selected <= address(12);
    read_window <= '1' when selected = '1' and address(11 downto 6) = "000000" and cpu_read = '1' else '0';
    write_window <= '1' when selected = '1' and address(11 downto 6) = "000001" and cpu_read = '0' else '0';
    fetcher <= to_integer(unsigned(address(2 downto 0)));
    function_code <= address(5 downto 3);
    data_state <= data_fetchers(fetcher) when fetcher < 5 and initialized(fetcher) = '1' else (others => '0');
    current_count <= count(fetcher) when fetcher >= 5 else unsigned(data_state(10 downto 0));
    current_top <= top(fetcher) when fetcher >= 5 else unsigned(data_state(18 downto 11));
    current_bottom <= bottom(fetcher) when fetcher >= 5 else unsigned(data_state(26 downto 19));
    current_flag <= flag(fetcher) when fetcher >= 5 else data_state(27);
    current_music <= music(fetcher) when fetcher >= 5 else '0';
    read_flag <= '1' when current_count(7 downto 0) = current_top else
                 '0' when current_count(7 downto 0) = current_bottom else current_flag;
    next_random <= random(6 downto 0) &
                    not (random(7) xor random(5) xor random(4) xor random(3));

    register_read <= read_window;
    display_read <= '1' when read_window = '1' and (function_code = "001" or function_code = "010") else '0';
    -- The fetchers walk backwards through the 2 KiB display ROM at $2000.
    display_address <= "0100" & std_logic_vector(not current_count);
    voices <= (music(7) and flag(7)) & (music(6) and flag(6)) & (music(5) and flag(5));
    with voices select amplitude <=
        x"4" when "001", x"5" when "010", x"9" when "011",
        x"6" when "100", x"A" when "101", x"B" when "110",
        x"F" when "111", x"0" when others;

    process (function_code, fetcher, amplitude, next_random, display_data, read_flag) is
    begin
        read_data <= (others => '0');
        case function_code is
            when "000" =>
                if fetcher < 4 then
                    read_data <= next_random;
                else
                    read_data <= "0000" & amplitude;
                end if;
            when "001" => read_data <= display_data;
            when "010" =>
                if read_flag = '1' then read_data <= display_data; end if;
            when "111" => read_data <= (others => read_flag);
            when others => null;
        end case;
    end process;

    process (data_state, read_window, read_flag, current_count, write_data, function_code) is
    begin
        data_update <= data_state;
        if read_window = '1' then
            data_update(27) <= read_flag;
            data_update(10 downto 0) <= std_logic_vector(current_count - 1);
        else
            case function_code is
                when "000" =>
                    data_update(27) <= '0';
                    data_update(18 downto 11) <= write_data;
                when "001" => data_update(26 downto 19) <= write_data;
                when "010" => data_update(7 downto 0) <= write_data;
                when "011" => data_update(10 downto 8) <= write_data(2 downto 0);
                when others => null;
            end case;
        end if;
    end process;
    update_data <= '1' when reset = '0' and cpu_cycle = '1' and fetcher < 5 and
                            (read_window = '1' or (write_window = '1' and function_code(2) = '0')) else '0';

    process (clk) is
    begin
        if rising_edge(clk) then
            if update_data = '1' then
                data_fetchers(fetcher) <= data_update;
            end if;
            if reset = '1' then
                initialized <= (others => '0');
            elsif update_data = '1' then
                initialized(fetcher) <= '1';
            end if;
        end if;
    end process;

    process (clk) is
        variable next_low : unsigned(7 downto 0);
    begin
        if rising_edge(clk) then
            if reset = '1' then
                count <= (others => (others => '0'));
                top <= (others => (others => '0'));
                bottom <= (others => (others => '0'));
                flag <= (others => '0');
                music <= (others => '0');
                random <= x"01";
                divider <= (others => '0');
            else
                if tick = '1' then
                    divider <= (others => '0');
                    for index in 5 to 7 loop
                        if music(index) = '1' then
                            if count(index)(7 downto 0) = 0 then
                                next_low := top(index);
                            else
                                next_low := count(index)(7 downto 0) - 1;
                            end if;
                            count(index)(7 downto 0) <= next_low;
                            if next_low <= bottom(index) then
                                flag(index) <= '0';
                            elsif next_low <= top(index) then
                                flag(index) <= '1';
                            end if;
                        end if;
                    end loop;
                elsif pause = '0' then
                    divider <= divider + 1;
                end if;

                if cpu_cycle = '1' and selected = '1' then
                    random <= next_random;
                    if write_window = '1' and function_code = "110" then
                        random <= x"01";
                    end if;
                    if read_window = '1' and fetcher >= 5 then
                        flag(fetcher) <= read_flag;
                        if current_music = '0' then
                            count(fetcher) <= current_count - 1;
                        end if;
                    elsif write_window = '1' and fetcher >= 5 then
                        case function_code is
                            when "000" =>
                                top(fetcher) <= unsigned(write_data);
                                flag(fetcher) <= '0';
                            when "001" => bottom(fetcher) <= unsigned(write_data);
                            when "010" =>
                                if current_music = '1' then
                                    count(fetcher)(7 downto 0) <= top(fetcher);
                                else
                                    count(fetcher)(7 downto 0) <= unsigned(write_data);
                                end if;
                            when "011" =>
                                count(fetcher)(10 downto 8) <= unsigned(write_data(2 downto 0));
                                music(fetcher) <= write_data(4);
                            when others => null;
                        end case;
                    end if;
                end if;
            end if;
        end if;
    end process;
end architecture;
