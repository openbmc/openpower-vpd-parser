#include "tool_help.hpp"

#include "tool_table.hpp"
#include "tool_utils.hpp"

#include <unistd.h>

#include <algorithm>
#include <functional>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace vpd
{

// ANSI escape sequence to print the text of a table column in red.
static constexpr auto RED = "\033[31m";

// ANSI escape sequences to print headings in bold green, options in yellow and
// to reset the color.
static constexpr auto BOLD_GREEN = "\033[1;32m";
static constexpr auto YELLOW = "\033[33m";
static constexpr auto RESET_COLOR = "\033[0m";

bool VpdToolHelp::printHelp(int argc, char** argv) const
{
    // Print generic help when no operation are provided.
    if (argc == 1)
    {
        std::cout << "No operation specified. Please provide an operation."
                  << std::endl;
        printGenericHelp();
        return true;
    }

    const std::vector<std::string> args(argv + 1, argv + argc);

    // Return early if --help / -h is not present.
    const bool wantHelp = std::ranges::any_of(args, [](const auto& arg) {
        return arg == "--help" || arg == "-h" || arg == "-help";
    });

    if (!wantHelp)
    {
        return false;
    }

    // Map every recognised operation flag (short and long form) to its print
    // method.
    const std::unordered_map<std::string,
                             std::function<void(const VpdToolHelp*)>>
        flagToHelp{{"-w", &VpdToolHelp::printWriteKeywordHelp},
                   {"--writeKeyword", &VpdToolHelp::printWriteKeywordHelp},
                   {"-r", &VpdToolHelp::printReadKeywordHelp},
                   {"--readKeyword", &VpdToolHelp::printReadKeywordHelp},
                   {"-i", &VpdToolHelp::printDumpInventoryHelp},
                   {"--dumpInventory", &VpdToolHelp::printDumpInventoryHelp},
                   {"-e", &VpdToolHelp::printValidateRedundantEepromHelp},
                   {"--validateRedundantEeprom",
                    &VpdToolHelp::printValidateRedundantEepromHelp},
                   {"--enterSplitMode", &VpdToolHelp::printEnterSplitModeHelp},
                   {"--exitSplitMode", &VpdToolHelp::printExitSplitModeHelp},
                   {"-o", &VpdToolHelp::printDumpObjectHelp},
                   {"--dumpObject", &VpdToolHelp::printDumpObjectHelp}};

    for (const auto& arg : args)
    {
        if (const auto it = flagToHelp.find(arg); it != flagToHelp.end())
        {
            it->second(this);
            return true;
        }
    }

    // No operation specified: print generic help.
    printGenericHelp();
    return true;
}

void VpdToolHelp::printGenericHelp() const noexcept
{
    // Colors are applied only when the output is a terminal.
    const bool useColor = isatty(STDOUT_FILENO) != 0;

    // Width of the column that holds the options of an operation.
    constexpr std::size_t optionColumnWidth{33};

    // Prints one operation, with only its options colored so that the
    // alignment of the description is not affected.
    const auto printOperation =
        [useColor](const std::string& options, const std::string& description) {
            std::cout << "  " << (useColor ? YELLOW : "") << options
                      << (useColor ? RESET_COLOR : "")
                      << std::string(optionColumnWidth - options.size(), ' ')
                      << description << "\n";
        };

    std::cout << "VPD Command Line Tool\n"
              << "Usage: vpd-tool <operation> --help\n\n"
              << (useColor ? BOLD_GREEN : "")
              << "Operations:" << (useColor ? RESET_COLOR : "") << "\n";

    printOperation("-r / --readKeyword",
                   "Read a keyword value from DBus or hardware");
    printOperation("-w / --writeKeyword",
                   "Write a keyword value to DBus and/or hardware");
    printOperation("-i / --dumpInventory", "Dump inventory information");
    printOperation("-e / --validateRedundantEeprom",
                   "Validate an EEPROM against its redundant copy");
    printOperation("--enterSplitMode",
                   "Configure the system to operate in split mode");
    printOperation("--exitSplitMode",
                   "Configure the system to exit split mode");
    printOperation("-o / --dumpObject",
                   "Dump inventory of a particular object path");

    std::cout
        << "\n"
        << "Use 'vpd-tool <operation> --help' for more information on a specific operation.\n";
}

void VpdToolHelp::printWriteKeywordHelp() const noexcept
{
    try
    {
        std::cout << "\nOptions supported by the write keyword operation\n";

        Table optionTable(' ', '|', true);
        optionTable.addColumn("Option", 26);
        optionTable.addColumn("Description", 80);
        optionTable.addColumn("Mandatory", 30);

        const types::TableInputData optionData{
            {"-O, --object",
             "D-Bus object path of the FRU. With -H, the EEPROM path is provided instead.",
             "Yes"},
            {"-K, --keyword", "Name of the keyword to be written.", "Yes"},
            {"-R, --record",
             "Name of the record that contains the keyword. If omitted, keyword VPD format is assumed.",
             "No"},
            {"-V, --value",
             "Keyword value to be written, in ASCII or hexadecimal format.",
             "Yes, if --file is not used"},
            {"--file",
             "Absolute path of the file that contains the keyword value to be written, in ASCII or hexadecimal format.",
             "Yes, if -V is not used"},
            {"-H, --Hardware",
             "CAUTION: Developer-only option. Writes only to the hardware path provided.",
             "No"},
        };

        optionTable.print(optionData, true);

        std::cout << "\nUsage of the write keyword operation\n";

        Table helpTable(' ', '|', true);
        helpTable.addColumn("Usage", 25);
        helpTable.addColumn("Example", 60, RED);
        helpTable.addColumn("Description", 60);
        helpTable.addColumn("Requires", 25);
        helpTable.addColumn("Return", 50);

        const types::TableInputData helpData{
            {"Write keyword using value",
             "vpd-tool -w -O <Object Path> -R <Record Name> -K <Keyword Name> -V <Value>",
             "Updates value on both hardware and cache(D-Bus).",
             "-w -O -K -R -V",
             "Success: Number of bytes written is returned. Failure: Error code is returned, and the error message is displayed on the console."},
            {"Write keyword using file",
             "vpd-tool -w --file <File Path> -O <Object Path> -R <Record Name> -K <Keyword Name>",
             "File should contain the value to be written. Updates value on both hardware and cache(D-Bus).",
             "-w --file -O -K -R", "Same as above"},
            {"Write keyword to hardware using value",
             "vpd-tool -w -H -O <EEPROM Path> -R <Record Name> -K <Keyword Name> -V <Value>",
             "CAUTION: -H is developer-only option. Updates data only on the hardware path provided. Data is not synced between primary and redundant EEPROMs.",
             "-w -H -O -K [-R] -V", "Same as above"},
            {"Write keyword to hardware using file",
             "vpd-tool -w -H --file <File path> -O <EEPROM path> -R <Record Name> -K <Keyword Name>",
             "File should contain the value to be written. Updates data only on the hardware path provided. CAUTION: -H is developer-only option. Data is not synced between primary and redundant EEPROMs.",
             "-w -H --file -O -K [-R]", "Same as above"},
        };

        helpTable.print(helpData, true);

        std::cout
            << "\nNote:\n"
            << "  1. Options in [] are optional.\n"
            << "     If -R is omitted, keyword VPD format is assumed.\n"
            << "  2. Keyword value should be in ASCII or hexadecimal format.\n"
            << "     ASCII example: 01234; hexadecimal example: 0x30313233\n";

        std::cout << "\nError codes for the write keyword operation\n";

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 36);

        const types::TableInputData errData{
            {"-2", "Input parameter(s) are invalid"},
            {"-3", "Record name is not provided"},
            {"-4", "Keyword value is not provided"},
            {"-5", "DBus call failed"},
            {"-6", "File system error"},
            {"-7", "File not found"},
            {"-8", "Standard exception occurred"},
            {"-9", "JSON Exception"},
            {"-10", "EEPROM path not found"},
            {"-11", "Empty file"},
            {"-12", "Keyword name is not provided"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-18", "CLI parse error"}};

        errTable.print(errData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print write keyword help. Please try again."
                  << std::endl;
    }
}

void VpdToolHelp::printReadKeywordHelp() const noexcept
{
    try
    {
        std::cout << "\nOptions supported by the read keyword operation\n";

        Table optionTable(' ', '|', true);
        optionTable.addColumn("Option", 26);
        optionTable.addColumn("Description", 80);
        optionTable.addColumn("Mandatory", 30);

        const types::TableInputData optionData{
            {"-O, --object",
             "D-Bus object path of the FRU. With -H, the EEPROM path is provided instead.",
             "Yes"},
            {"-K, --keyword", "Name of the keyword to be read.", "Yes"},
            {"-R, --record",
             "Name of the record that contains the keyword. If omitted, keyword VPD format is assumed.",
             "No"},
            {"--file",
             "Absolute path of the file in which the keyword value is saved.",
             "No"},
            {"-H, --Hardware",
             "CAUTION: Developer-only option. Reads data directly from the hardware path provided.",
             "No"},
        };

        optionTable.print(optionData, true);

        std::cout << "\nUsage of the read keyword operation\n";

        Table usageTable(' ', '|', true);
        usageTable.addColumn("Usage", 28);
        usageTable.addColumn("Example", 50, RED);
        usageTable.addColumn("Description", 46);
        usageTable.addColumn("Requires", 24);
        usageTable.addColumn("Return", 50);

        const types::TableInputData usageData = {
            {"Read keyword from cache(D-Bus)",
             "vpd-tool -r -O <Object Path> -R <Record Name> -K <Keyword name>",
             "Reads keyword value from cache(D-Bus) for the given record.",
             "-r -O -K -R",
             "Success: Number of bytes read is returned, and the keyword value is displayed on the console. "
             "Failure: Error code is returned, and the error message is displayed on the console."},
            {"Read keyword from hardware",
             "vpd-tool -r -H -O <EEPROM Path> -R <Record Name> -K <Keyword Name>",
             "Reads keyword value from hardware. Reads data directly from the hardware path provided.",
             "-r -H -O -K [-R]", "Same as above"},
            {"Read keyword from cache(D-Bus) and save value to file",
             "vpd-tool -r -O <Object path> -R <Record name> -K <Keyword Name> --file <File path>",
             "Reads keyword value and saves it to the file path provided.",
             "-r -O -K -R --file", "Same as above"},
            {"Read keyword from hardware and save value to file",
             "vpd-tool -r -H -O <EEPROM Path> -R <Record Name> -K <Keyword Name> --file <File path>",
             "Reads keyword value from hardware and saves it to the file path provided.",
             "-r -H -O -K [-R] --file", "Same as above"}};

        usageTable.print(usageData, true);

        std::cout << "\nNote:\n"
                  << "  Options in [] are optional.\n"
                  << "  If -R is omitted, keyword VPD format is assumed.\n";

        std::cout << "\nError codes for the read keyword operation\n";

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 38);

        const types::TableInputData errData = {
            {"-2", "Input parameter(s) are invalid"},
            {"-3", "Record name is not provided"},
            {"-5", "DBus call failed"},
            {"-6", "File system error"},
            {"-7", "File not found"},
            {"-8", "Standard exception occurred"},
            {"-9", "JSON parse error"},
            {"-10", "EEPROM path not found"},
            {"-11", "Empty file"},
            {"-12", "Keyword name is not provided"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-18", "CLI parse error"}};

        errTable.print(errData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print read keyword help. Please try again"
                  << std::endl;
    }
}

void VpdToolHelp::printValidateRedundantEepromHelp() const noexcept
{
    try
    {
        std::cout
            << "Operation: validateRedundantEeprom\n\n"
            << "Description:\n"
            << "  Validates a primary EEPROM against its redundant EEPROM copy.\n"
            << "  Only the primary EEPROM path should be provided as input.\n"
            << "  Providing a redundant EEPROM path is not supported.\n\n"
            << "Usage:\n"
            << "  vpd-tool --validateRedundantEeprom -O <EEPROM Path>\n"
            << "  vpd-tool -e -O <EEPROM Path>\n\n"
            << "Return values:\n"
            << "  Success (0): EEPROM validation succeeded. A confirmation message is printed\n"
            << "               to the console.\n"
            << "  Failure :    Error code is returned and error message is displayed on the console.\n"
            << "               Check the system journal logs for more details.\n";

        std::cout << "\nError codes for validate redundant EEPROM operation\n";

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 38);

        const types::TableInputData errData = {
            {"-1",
             "Data mismatch detected between primary and redundant eeproms"},
            {"-2", "Invalid input parameter"},
            {"-5", "D-Bus call failed"},
            {"-8", "Standard exception"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-18", "CLI parse error"}};

        errTable.print(errData);
    }
    catch (const std::exception& ex)
    {
        std::cerr
            << "Failed to print validate redundant EEPROM help text, error: "
            << ex.what() << "Please try again." << std::endl;
    }
}

void VpdToolHelp::printDumpInventoryHelp() const noexcept
{
    try
    {
        std::cout << "\nOptions supported by the dump inventory operation\n";

        Table optionTable(' ', '|', true);
        optionTable.addColumn("Option", 26);
        optionTable.addColumn("Description", 80);
        optionTable.addColumn("Mandatory", 30);

        const types::TableInputData optionData{
            {"-t, --table",
             "Dumps the inventory in tabular format. If omitted, JSON format is used.",
             "No"},
            {"-c, --chassis",
             "Chassis ID. Dumps the inventory of the FRUs present in the specified chassis only.",
             "No"},
        };

        optionTable.print(optionData, true);

        std::cout << "\nUsage of the dump inventory operation\n";

        Table usageTable(' ', '|', true);
        usageTable.addColumn("Usage", 25);
        usageTable.addColumn("Example", 25, RED);
        usageTable.addColumn("Description", 60);
        usageTable.addColumn("Requires", 20);
        usageTable.addColumn("Return", 53);

        const types::TableInputData usageData = {
            {"Dump inventory", "vpd-tool -i",
             "Dumps inventory data for the FRUs present in the system to the console in JSON format.",
             "-i",
             "Success: Dumps inventory data to the console. "
             "Failure: Error code is returned and the error message is displayed on the console."},
            {"Dump inventory in tabular format", "vpd-tool -i -t",
             "Dumps inventory data for the FRUs present in the system to the console in tabular format.",
             "-i -t", "Same as above"},
            {"Dump chassis inventory", "vpd-tool -i -c <Chassis ID>",
             "Dumps inventory data for the FRUs present in the specified chassis to the console in JSON format.",
             "-i -c",
             "Success: Dumps chassis-specific inventory data. "
             "Failure: Error code is returned and the error message is displayed on the console."},
            {"Dump chassis inventory in tabular format",
             "vpd-tool -i -t -c <Chassis ID>",
             "Dumps inventory data for the FRUs present in the specified chassis to the console in tabular format.",
             "-i -c -t", "Same as above"},
        };

        usageTable.print(usageData, true);

        std::cout << "\nError codes for the dump inventory operation\n";

        Table errorTable(' ', '|', true);
        errorTable.addColumn("Code", 8);
        errorTable.addColumn("Description", 40);

        const types::TableInputData errorData = {
            {"-2", "Input parameter(s) are invalid"},
            {"-5", "DBus call failed"},
            {"-8", "Standard exception occurred"},
            {"-9", "JSON parse error"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-15", "Chassis Id is not provided"},
            {"-18", "CLI parse error"}};

        errorTable.print(errorData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print dump inventory help, error: " << ex.what()
                  << ". Please try again." << std::endl;
    }
}

void VpdToolHelp::printEnterSplitModeHelp() const noexcept
{
    try
    {
        std::cout
            << "Note:\n"
            << "  This command is restricted to lab use and is not supported\n"
            << "  in the field.\n\n";

        Table usageTable(' ', '|', true);
        usageTable.addColumn("Usage", 28);
        usageTable.addColumn("Example", 50, RED);
        usageTable.addColumn("Description", 46);
        usageTable.addColumn("Requires", 24);
        usageTable.addColumn("Return", 50);

        const types::TableInputData usageData = {
            {"Enter split mode", "vpd-tool --enterSplitMode",
             "Sets the system environment to enter split mode. Note : Expects system VPD file is copied to '/var/lib/vpd/file/' location.",
             "--enterSplitMode",
             "Success: Success message is displayed on the console. Failure: Error code is returned and error message is displayed on the console."},
            {"Enter split mode using file",
             "vpd-tool --enterSplitMode --file <System VPD Path>",
             "Sets the system environment to enter split mode. System VPD Path should be provided as input using --file option.",
             "--enterSplitMode --file", "Same as above"}};

        usageTable.print(usageData, true);

        std::cout << "\nError codes for the enter split mode operation\n";

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 50);

        const types::TableInputData errData = {
            {"-1", "Operation failed"},
            {"-2", "Input parameter(s) are invalid"},
            {"-6", "File system error"},
            {"-7", "File not found at file-mode VPD path"},
            {"-8", "Standard exception occurred"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-16", "System command failed"},
            {"-17", "U-Boot variable not found or unexpected output"},
            {"-18", "CLI parse error"}};

        errTable.print(errData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print help text for enter split mode, reason: "
                  << ex.what() << ".\n Please try again." << std::endl;
    }
}

void VpdToolHelp::printExitSplitModeHelp() const noexcept
{
    try
    {
        std::cout
            << "Exit split mode\n\n"
            << "Note:\n"
            << "  This command is restricted to lab use and is not supported\n"
            << "  in the field.\n\n"
            << "Usage:\n"
            << "  vpd-tool --exitSplitMode\n\n"
            << "Description:\n"
            << "  Resets the system environment configured during split-mode setup.\n\n"
            << "Return values:\n"
            << "  Success (0): System is ready to exit split mode. A confirmation\n"
            << "               message is printed to the console.\n"
            << "  Failure :    Error code is returned and the error message is\n"
            << "               displayed on the console.\n";

        std::cout << "\nError codes for the exit split mode operation\n";

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 50);

        const types::TableInputData errData = {
            {"-1", "Operation failed"},
            {"-8", "Standard exception occurred"},
            {"-16", "System command failed"},
            {"-17", "U-Boot variable not found or unexpected output"},
        };

        errTable.print(errData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print help text for exit split mode, reason: "
                  << ex.what() << ".\n Please try again." << std::endl;
    }
}

void VpdToolHelp::printDumpObjectHelp() const noexcept
{
    try
    {
        std::cout
            << "   Dumps inventory of specified object in JSON format.\n\n"
            << "Usage: \n"
            << "  vpd-tool -o -O <Object Path>\n"
            << "  vpd-tool --dumpObject -O <Object Path>\n\n"
            << "Return values:\n"
            << "  Success (0) : Dumps the inventory of specified object on console.\n"
            << "  Failure     : Error code is returned and error message is displayed on console.\n\n";

        std::cout << "Error codes for the dump object operation" << std::endl;

        Table errTable(' ', '|', true);
        errTable.addColumn("Code", 8);
        errTable.addColumn("Description", 50);

        const types::TableInputData errorData = {
            {"-2", "Input parameter(s) are invalid"},
            {"-5", "DBus call failed"},
            {"-8", "Standard exception occurred"},
            {"-9", "JSON parse error"},
            {"-13", "Received invalid data type value from DBus"},
            {"-14", "Operation is not allowed"},
            {"-18", "CLI parse error"}};

        errTable.print(errorData);
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Failed to print help text for dump object, reason: "
                  << ex.what() << ".\n Please try again." << std::endl;
    }
}
} // namespace vpd
