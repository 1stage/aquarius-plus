-- SPDX-License-Identifier: GPL-3.0-or-later
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity atari_cart_map is
    port (
        clk, reset, cpu_cycle, cpu_read : in std_logic;
        mode : in std_logic_vector(3 downto 0);
        last_bank : in std_logic_vector(3 downto 0);
        address : in std_logic_vector(12 downto 0);
        cpu_data : in std_logic_vector(7 downto 0);
        rom_address : out std_logic_vector(14 downto 0);
        ram_address : out std_logic_vector(10 downto 0);
        ram_read_port, ram_write_port : out std_logic
    );
end entity;

architecture rtl of atari_cart_map is
    signal bank, next_bank : unsigned(2 downto 0) := "000";
    type segments_t is array (0 to 2) of std_logic_vector(2 downto 0);
    signal segments : segments_t := ("100", "101", "110");
    signal e0_bank : std_logic_vector(2 downto 0);
    signal lower_bank : std_logic_vector(3 downto 0) := "0000";
    signal half_bank : std_logic_vector(3 downto 0);
    signal e7_upper_bank : std_logic_vector(1 downto 0) := "00";
    signal e7_lower_ram, e7_upper_ram : std_logic;
    signal fe_bank, fe_armed, fe_running : std_logic := '0';
    signal superchip : std_logic;
begin
    process (address, mode, bank) is
        variable offset : unsigned(11 downto 0);
    begin
        offset := unsigned(address(11 downto 0));
        next_bank <= bank;
        if address(12) = '1' then
            case mode is
                when x"2" | x"8" | x"F" => -- F8, F8SC and DPC
                    if offset >= x"FF8" and offset <= x"FF9" then
                        next_bank <= resize(offset - x"FF8", 3);
                    end if;
                when x"3" | x"9" => -- F6 and F6SC
                    if offset >= x"FF6" and offset <= x"FF9" then
                        next_bank <= resize(offset - x"FF6", 3);
                    end if;
                when x"4" | x"A" => -- F4 and F4SC
                    if offset >= x"FF4" and offset <= x"FFB" then
                        next_bank <= resize(offset - x"FF4", 3);
                    end if;
                when x"6" => -- CBS RAM Plus (FA)
                    if offset >= x"FF8" and offset <= x"FFA" then
                        next_bank <= resize(offset - x"FF8", 3);
                    end if;
                when others => null;
            end case;
        end if;
    end process;

    process (clk) is
    begin
        if rising_edge(clk) then
            if reset = '1' then
                case mode is
                    when x"2" | x"8" | x"F" => bank <= "001";
                    when x"6" => bank <= "010";
                    when others => bank <= "000";
                end case;
                segments <= ("100", "101", "110");
                lower_bank <= "0000";
                e7_upper_bank <= "00";
                fe_bank <= '0';
                fe_armed <= '0';
                fe_running <= '0';
            elsif cpu_cycle = '1' then
                bank <= next_bank;
                if mode = x"B" and address(12 downto 5) = x"FF" then
                    case address(4 downto 3) is
                        when "00" => segments(0) <= address(2 downto 0);
                        when "01" => segments(1) <= address(2 downto 0);
                        when "10" => segments(2) <= address(2 downto 0);
                        when others => null;
                    end case;
                end if;
                if mode = x"C" then -- FE samples D5 one access after $01FE.
                    if fe_running = '0' then
                        -- The reset sequence includes a dummy read of $01FE.
                        -- Take both reset vector bytes from the startup bank.
                        if address = std_logic_vector(to_unsigned(16#1FFD#, address'length)) and cpu_read = '1' then
                            fe_running <= '1';
                        end if;
                    elsif fe_armed = '1' then
                        fe_bank <= not cpu_data(5);
                        fe_armed <= '0';
                    elsif address = std_logic_vector(to_unsigned(16#01FE#, address'length)) then
                        fe_armed <= '1';
                    end if;
                end if;
                if mode = x"D" and cpu_read = '0' and address(12 downto 6) = "0000000" then
                    -- Tigervision shares writes to the first $40 addresses with the TIA.
                    lower_bank <= cpu_data(3 downto 0) and last_bank;
                end if;
                if mode = x"E" and address(12 downto 5) = x"FF" then
                    if address(4 downto 3) = "01" and address(2) = '0' then
                        e7_upper_bank <= address(1 downto 0);
                    elsif address(4 downto 3) = "00" then
                        if address(2 downto 0) = "111" then
                            lower_bank <= "0111"; -- 1 KiB RAM with separate write and read ports.
                        elsif last_bank = x"3" then
                            if address(2) = '1' then lower_bank <= "00" & address(1 downto 0); end if;
                        elsif last_bank = x"5" and unsigned(address(2 downto 0)) >= 2 then
                            lower_bank <= '0' & std_logic_vector(unsigned(address(2 downto 0)) - 2);
                        else
                            lower_bank <= '0' & address(2 downto 0);
                        end if;
                    end if;
                end if;
            end if;
        end if;
    end process;

    with address(11 downto 10) select e0_bank <=
        segments(0) when "00", segments(1) when "01", segments(2) when "10",
        "111" when others;

    half_bank <= last_bank when address(11) = '1' else lower_bank;
    rom_address <= "00000" & address(9 downto 0) when mode = x"5" else
                   "0000" & address(10 downto 0) when mode = x"1" or mode = x"7" else
                   "00" & e0_bank & address(9 downto 0) when mode = x"B" else
                   "00" & fe_bank & address(11 downto 0) when mode = x"C" else
                   half_bank & address(10 downto 0) when mode = x"D" or mode = x"E" else
                   std_logic_vector(next_bank) & address(11 downto 0);

    superchip <= '1' when mode = x"8" or mode = x"9" or mode = x"A" else '0';
    e7_lower_ram <= '1' when mode = x"E" and address(12 downto 11) = "10" and lower_bank = x"7" else '0';
    e7_upper_ram <= '1' when mode = x"E" and address(12 downto 9) = "1100" else '0';
    ram_write_port <= '1' when (superchip = '1' and address(12 downto 7) = "100000") or
                               (mode = x"6" and address(12 downto 8) = "10000") or
                               (e7_lower_ram = '1' and address(10) = '0') or
                               (e7_upper_ram = '1' and address(8) = '0') else '0';
    ram_read_port <= '1' when (superchip = '1' and address(12 downto 7) = "100001") or
                              (mode = x"6" and address(12 downto 8) = "10001") or
                              (e7_lower_ram = '1' and address(10) = '1') or
                              (e7_upper_ram = '1' and address(8) = '1') else '0';
    ram_address <= '1' & e7_upper_bank & address(7 downto 0) when e7_upper_ram = '1' else
                   '0' & address(9 downto 0) when e7_lower_ram = '1' else
                   "0000" & address(6 downto 0) when superchip = '1' else
                   "000" & address(7 downto 0);
end architecture;
