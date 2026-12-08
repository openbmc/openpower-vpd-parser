#include "parser_factory.hpp"

#include "constants.hpp"
#include "ddimm_parser.hpp"
#include "exceptions.hpp"
#include "ipz_parser.hpp"
#include "isdimm_parser.hpp"
#include "keyword_vpd_parser.hpp"

namespace vpd
{

/**
 * @brief Type of VPD formats.
 */
enum vpdType
{
    IPZ_VPD,                /**< IPZ VPD type */
    KEYWORD_VPD,            /**< Keyword VPD type */
    DDR4_DDIMM_MEMORY_VPD,  /**< DDR4 DDIMM Memory VPD type */
    DDR5_DDIMM_MEMORY_VPD,  /**< DDR5 DDIMM Memory VPD type */
    DDR4_ISDIMM_MEMORY_VPD, /**< DDR4 ISDIMM Memory VPD type */
    DDR5_ISDIMM_MEMORY_VPD, /**< DDR5 ISDIMM Memory VPD type */
    INVALID_VPD_FORMAT      /**< Invalid VPD type */
};

/**
 * @brief API to get the type of VPD.
 *
 * @param[in] vpdVector - VPD file content
 *
 * @return Type of VPD data, "INVALID_VPD_FORMAT" in case of unknown type.
 */
static vpdType vpdTypeCheck(const types::BinaryVector& vpdVector)
{
    // The EEPROM-backed vector is read at fixed offsets below (byte 11 for
    // the IPZ tag, bytes 2 and 3 for the SPD type checks). An EEPROM that
    // reports fewer bytes than the largest fixed offset is malformed, not a
    // candidate for any format; reject it before the first index so no
    // branch can read past the end of the data.
    if (vpdVector.size() < (constants::IPZ_DATA_START + 1))
    {
        return vpdType::INVALID_VPD_FORMAT;
    }

    if (vpdVector[constants::IPZ_DATA_START] == constants::IPZ_DATA_START_TAG)
    {
        return vpdType::IPZ_VPD;
    }
    else if (vpdVector[constants::KW_VPD_DATA_START] ==
             constants::KW_VPD_START_TAG)
    {
        return vpdType::KEYWORD_VPD;
    }
    else if (((vpdVector[constants::SPD_BYTE_3] &
               constants::SPD_BYTE_BIT_0_3_MASK) ==
              constants::SPD_MODULE_TYPE_DDIMM))
    {
        std::string is11SFormat;
        if (vpdVector.size() > (constants::DDIMM_11S_BARCODE_START +
                                constants::DDIMM_11S_BARCODE_LEN))
        {
            // Read first 3 Bytes to check the 11S bar code format
            for (uint8_t byteIndex = 0;
                 byteIndex < constants::DDIMM_11S_FORMAT_LEN; byteIndex++)
            {
                is11SFormat +=
                    vpdVector[constants::DDIMM_11S_BARCODE_START + byteIndex];
            }
        }

        if (is11SFormat.compare(constants::DDIMM_11S_BARCODE_START_TAG) == 0)
        {
            // DDIMM memory VPD format
            if ((vpdVector[constants::SPD_BYTE_2] & constants::SPD_BYTE_MASK) ==
                constants::SPD_DRAM_TYPE_DDR5)
            {
                return vpdType::DDR5_DDIMM_MEMORY_VPD;
            }

            if ((vpdVector[constants::SPD_BYTE_2] & constants::SPD_BYTE_MASK) ==
                constants::SPD_DRAM_TYPE_DDR4)
            {
                return vpdType::DDR4_DDIMM_MEMORY_VPD;
            }
        }

        Logger::getLoggerInstance()->logMessage(
            "11S format is not found in the DDIMM VPD.");
        return vpdType::INVALID_VPD_FORMAT;
    }
    else if ((vpdVector[constants::SPD_BYTE_2] & constants::SPD_BYTE_MASK) ==
             constants::SPD_DRAM_TYPE_DDR5)
    {
        // ISDIMM memory VPD format
        return vpdType::DDR5_ISDIMM_MEMORY_VPD;
    }
    else if ((vpdVector[constants::SPD_BYTE_2] & constants::SPD_BYTE_MASK) ==
             constants::SPD_DRAM_TYPE_DDR4)
    {
        // ISDIMM memory VPD format
        return vpdType::DDR4_ISDIMM_MEMORY_VPD;
    }

    return vpdType::INVALID_VPD_FORMAT;
}

std::shared_ptr<ParserInterface> ParserFactory::getParser(
    const types::BinaryVector& vpdVector, const std::string& vpdFilePath,
    size_t vpdStartOffset)
{
    if (vpdVector.empty())
    {
        throw std::runtime_error(std::string(__FUNCTION__) +
                                 "Empty VPD vector passed to parser factory");
    }

    vpdType type = vpdTypeCheck(vpdVector);

    switch (type)
    {
        case vpdType::IPZ_VPD:
        {
            return std::make_shared<IpzVpdParser>(vpdVector, vpdFilePath,
                                                  vpdStartOffset);
        }

        case vpdType::KEYWORD_VPD:
        {
            return std::make_shared<KeywordVpdParser>(vpdVector, vpdFilePath);
        }

        case vpdType::DDR5_DDIMM_MEMORY_VPD:
        case vpdType::DDR4_DDIMM_MEMORY_VPD:
        {
            return std::make_shared<DdimmVpdParser>(vpdVector);
        }

        case vpdType::DDR4_ISDIMM_MEMORY_VPD:
        case vpdType::DDR5_ISDIMM_MEMORY_VPD:
        {
            // return shared pointer to class object.
            Logger::getLoggerInstance()->logMessage(
                "ISDIMM parser selected for VPD path: " + vpdFilePath);
            return std::make_shared<JedecSpdParser>(vpdVector);
        }

        default:
            throw DataException(std::string(__FUNCTION__) +
                                " : Unable to determine VPD format");
    }
}
} // namespace vpd
