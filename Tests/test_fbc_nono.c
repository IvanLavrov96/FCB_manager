


#include "ut_std_includes.h"
#include "unity.h"

#include "live_config_saver.h"
//#include "project_nvds_conf.h"

#include "mock_CmnApi_ExtFlash.h"
#include "mock_CmnApi_Crc.h"
#include "mock_sys_log_api.h"

extern LCS_info_list_t modules_info_list_g;
extern bool lcs_is_initiated;

static uint8_t fake_sector[4096];
static uint8_t help_sector[4096];
uint16_t dummy_val;

bool erase_sector_on_setup = true;
bool erase_list_on_setup = true;
bool set_is_init_flag_on_setup = false;

uint32_t sector_write_concurent_offset = 0;

LCS_module_header_t good_header =
{
		.magic_number = 0xAABB,
		.module_data_active = 0xFF,
};


void setUp(void)
{
	if(erase_list_on_setup)
	{
		memset(&modules_info_list_g,0,sizeof(LCS_info_list_t));
	}
	if(erase_sector_on_setup)
	{
		memset(fake_sector,0xFF,sizeof(fake_sector));
		memset(help_sector,0xFF,sizeof(fake_sector));
	}
	if(set_is_init_flag_on_setup)
	{
		lcs_is_initiated = true;
	}
	else
	{
		lcs_is_initiated = false;
	}
	sector_write_concurent_offset = 0;

	good_header.magic_number = 0xAABB;
	good_header.module_data_active = 0xFF;
}

void tearDown(void)
{

}


LCS_module_header_t create_header_and_chunk( uint8_t** chunk_out, uint8_t data_fix)
{
	LCS_module_header_t header_out;
	header_out.magic_number = 0xAABB;
	header_out.module_data_active = 0xFF;
	header_out.module_data_crc = data_fix;
	header_out.module_data_size =(rand() % 118) + 1;
	header_out.module_id =(rand() % LCS_MODULES_TOTAL);

	*chunk_out = (uint8_t*)malloc(sizeof(uint8_t)*header_out.module_data_size);

	for(int i = 0; i < header_out.module_data_size; i++)
	{
		(*chunk_out)[i] = data_fix;
	}
	return header_out;
}

void fill_headers_and_payloads(LCS_module_header_t **headers, uint8_t ***payloads,size_t *total_chunks, size_t* total_size, LCS_info_list_t* filled_list, uint32_t idxs_of_latest_data[LCS_MODULES_TOTAL]) {

	size_t chunks = 0;
    size_t total_len = 0;
    bool if_to_break = false;
    *headers = NULL;
    *payloads = NULL;


    while (1) {
        // Randomly determine payload size (1 to 118 bytes)
        size_t payload_size = (rand() % 118) + 1;
        size_t size_to_go = 4096 - (total_len + sizeof(LCS_module_header_t)*2) - 1;
        if (118 >= size_to_go) {
        	payload_size = size_to_go;
        	if_to_break = true;
        }
        //[][10][100][10][55]

        // Allocate or expand headers array
        *headers = realloc(*headers, (chunks + 1) * sizeof(LCS_module_header_t));
        if (!*headers) {
            printf("Failed to reallocate headers memory!\n");
            exit(1);
        }

        // Allocate or expand payloads array
        *payloads = realloc(*payloads, (chunks + 1) * sizeof(uint8_t *));
        if (!*payloads) {
            printf("Failed to reallocate payloads memory!\n");
            exit(1);
        }

        // Allocate memory for the current payload
        (*payloads)[chunks] = malloc(payload_size);
        if (!(*payloads)[chunks]) {
            printf("Failed to allocate memory for payload %zu!\n", chunks);
            exit(1);
        }

        // Fill the payload with random data
        for (size_t i = 0; i < payload_size; i++) {
            (*payloads)[chunks][i] = (uint8_t)(rand() % 256);
        }

        // Fill the header
        (*headers)[chunks].magic_number = 0xAABB;
        (*headers)[chunks].module_id = (HWTP_LCS_Modules_e)(rand() % 5); // Random module ID
        (*headers)[chunks].module_data_size = payload_size;
        (*headers)[chunks].module_data_crc= 0xAABB; //  not calculated
        (*headers)[chunks].module_data_active = 0; // Active flag set to 1

        if(false == filled_list->list_of_module_infos_g[(*headers)[chunks].module_id].in_use)
        {
            filled_list->list_of_module_infos_g[(*headers)[chunks].module_id].in_use = true;
            filled_list->num_of_active_modules +=1;
        }
        filled_list->list_of_module_infos_g[(*headers)[chunks].module_id].latest_offset = total_len;
        filled_list->list_of_module_infos_g[(*headers)[chunks].module_id].module_data_size = payload_size;

        idxs_of_latest_data[(*headers)[chunks].module_id] = chunks;

        chunks++;
        total_len += sizeof(LCS_module_header_t);
        total_len += payload_size;
        filled_list->last_valid_offset = total_len;

        if(if_to_break)
        {
        	break;
        }
    }

    for(int i = 0; i < LCS_MODULES_TOTAL; i++)
    {
    	if(filled_list->list_of_module_infos_g[i].in_use)
    		(*headers)[idxs_of_latest_data[i]].module_data_active = 0xFF;
    }

    printf("\n total len = %d \n", total_len);
    *total_chunks = chunks;
    *total_size = total_len;
}


bool fake_read(uint32_t offset, size_t size, uint8_t* pdst, int a)
{
	(void)(a);
	memcpy(pdst, &fake_sector[offset - NVDS_PARTITION_LCS_OFFSET],size);
	return true;
}

bool fake_write(uint32_t offset, size_t size, uint8_t* psrc, int a)
{
	(void)(a);
	memcpy(&fake_sector[offset - NVDS_PARTITION_LCS_OFFSET],psrc ,size);
	return true;
}

bool fake_erase(uint32_t offset, size_t size)
{
	memset(fake_sector,0xff,sizeof(fake_sector));
	return true;
}

void sector_write_concurent(uint8_t* psrc,size_t size)
{
	memcpy(&fake_sector[sector_write_concurent_offset],psrc ,size);
	sector_write_concurent_offset += size;

}

void log_expect_severity(HWTP_SYS_LOG_Severity_e sev)
{
	SYS_LOG_write_Expect(0,sev," ");
	SYS_LOG_write_IgnoreArg_moduleID();
	SYS_LOG_write_IgnoreArg_msg();
}

void log_expect_severity_and_text(HWTP_SYS_LOG_Severity_e sev, char* text)
{
	SYS_LOG_write_Expect(0,sev,text);
	SYS_LOG_write_IgnoreArg_moduleID();
}


void test_dummy(void)
{
	TEST_ASSERT_TRUE(true);
}




void test_LCS_init_RecreateFuncSucsessNoData(void)
{

	modules_info_list_g.num_of_active_modules = 5;
	modules_info_list_g.last_valid_offset = 5;
	modules_info_list_g.validation_crc = 0;


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst(fake_sector,4096);
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(5);

	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_NOT_EQUAL(0,modules_info_list_g.validation_crc);
}

void test_LCS_init_RecreateFuncReadFailed(void)
{
	modules_info_list_g.validation_crc = 0;

	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_ERROR);


	bool res = LCS_init();
	TEST_ASSERT_FALSE(res);

}

void test_LCS_init_RecreateFuncFirstRecordValid(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(header1.module_data_crc);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(20);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_EQUAL(20,modules_info_list_g.validation_crc);

}

void test_LCS_init_RecreateRecordInvalid_Name(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	HWTP_LCS_Modules_e old_header_name = header1.module_id;
	header1.module_id = 0xFA;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);


	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(20);

	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[old_header_name].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[old_header_name].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[old_header_name].module_data_size);

}

void test_LCS_init_RecreateRecordInvalid_Size(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	HWTP_LCS_Modules_e old_header_size = header1.module_data_size;
	header1.module_data_size = 0xFFFF;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,old_header_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(header1.module_data_crc);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = old_header_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecordInvalid_SizeZero(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	HWTP_LCS_Modules_e old_header_size = header1.module_data_size;
	header1.module_data_size = 0;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,old_header_size);


	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(header1.module_data_crc);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = old_header_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecordInvalid_CRC(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecordInvalid_NotActive(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	header1.module_data_active = 0;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);


}

void test_LCS_init_RecreateRecordInvalid_FlagCorrupted(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	header1.module_data_active = 0xFE;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_WARNING);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecord_Sucsess_after_inactive(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	header1.module_data_active = 0;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);
	header2.module_id = header1.module_id;
	sector_write_concurent((uint8_t*)&header2,sizeof(LCS_module_header_t));
	sector_write_concurent(data2,header2.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1) +
							   header2.module_data_size + sizeof(header2);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size + sizeof(header1),modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}


void test_LCS_init_RecreateRecord_Sucsess_after_junk(void)
{
	ExtFlash_Read_Stub(fake_read);

	char* junk = "asdasdfdlkfasdfklndlkajnbgakngdskjlsfhgnlskfdgnkljgnalgjndfklg";
	sector_write_concurent((uint8_t*)junk,strlen(junk));

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = strlen(junk) + header1.module_data_size + sizeof(header1);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(strlen(junk),modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(header1.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecord_Sucsess_after_header_only(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);
	uint16_t crc_of_some_randon_data = 0x51;
	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));

	header2.module_id = header1.module_id;
	sector_write_concurent((uint8_t*)&header2,sizeof(LCS_module_header_t));
	sector_write_concurent(data2,header2.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(crc_of_some_randon_data);
	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = sizeof(header1) +
							   header2.module_data_size + sizeof(header2);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(sizeof(header1),modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecord_Sucsess_after_zero_padding(void)
{
	ExtFlash_Read_Stub(fake_read);

	char* junk = "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00";
	sector_write_concurent((uint8_t*)junk,strlen(junk));

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = strlen(junk) + header1.module_data_size + sizeof(header1);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(strlen(junk),modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(header1.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecord_Sucsess_after_one_nomagic(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	header1.magic_number = 0xFF;
	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);
	header2.module_id = header1.module_id;
	sector_write_concurent((uint8_t*)&header2,sizeof(LCS_module_header_t));
	sector_write_concurent(data2,header2.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1) +
							   header2.module_data_size + sizeof(header2);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size + sizeof(header1),modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);

}

void test_LCS_init_RecreateRecord_Sucsess_after_valid(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);
	sector_write_concurent((uint8_t*)&header2,sizeof(LCS_module_header_t));
	sector_write_concurent(data2,header2.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1) +
							   header2.module_data_size + sizeof(header2);

	TEST_ASSERT_EQUAL(2,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);

	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header2.module_id].module_data_size);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header2.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size + sizeof(header1),modules_info_list_g.list_of_module_infos_g[header2.module_id].latest_offset);

}

void test_LCS_init_RecreateRecord_Sucsess_latest_offset_is_after_junk(void)
{
	ExtFlash_Read_Stub(fake_read);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);

	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	sector_write_concurent((uint8_t*)&header1,sizeof(LCS_module_header_t));
	sector_write_concurent(data1,header1.module_data_size);

	char* junk = "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00";
	sector_write_concurent((uint8_t*)junk,strlen(junk));

	sector_write_concurent((uint8_t*)&header2,sizeof(LCS_module_header_t));
	sector_write_concurent(data2,header2.module_data_size);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	log_expect_severity(HWTP_SYS_LOG_SEVERITY_INFO);

	bool res = LCS_init();
	TEST_ASSERT_TRUE(res);

	uint32_t expected_offset = header1.module_data_size + sizeof(header1) +
								strlen(junk) +
							   header2.module_data_size + sizeof(header2);

	TEST_ASSERT_EQUAL(2,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);

	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header2.module_id].module_data_size);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header2.module_id].in_use);
	TEST_ASSERT_EQUAL(header1.module_data_size + sizeof(header1) + strlen(junk),modules_info_list_g.list_of_module_infos_g[header2.module_id].latest_offset);

}



void test_LCS_save_data_NotInitiated(void)
{
	lcs_is_initiated = false;
	uint8_t test_buff[128];
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_NOT_INITIATED\n");
	bool res = LCS_save_data(0,test_buff,1);
	TEST_ASSERT_FALSE(res);
	set_is_init_flag_on_setup = true;
}


void test_LCS_save_data_NameOutOfBounds(void)
{
	uint8_t test_buff[128];
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_MODULE_UNKNOWN\n");
	bool res = LCS_save_data(0xFF,test_buff,0);
	TEST_ASSERT_FALSE(res);
}

void test_LCS_save_data_SizeTooBig(void)
{
	uint8_t test_buff[128];
	uint16_t big_size = 128 - sizeof(LCS_module_header_t) + 1;
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_WRITING_MODULE_SIZE_EXCESSIVE\n");
	bool res = LCS_save_data(0,test_buff,big_size);
	TEST_ASSERT_FALSE(res);
}

void test_LCS_save_data_SizeZero(void)
{
	uint8_t test_buff[128];
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_WRITING_MODULE_SIZE_ZERO\n");
	bool res = LCS_save_data(0,test_buff,0);
	TEST_ASSERT_FALSE(res);
}



void test_LCS_save_data_FailOnWriting(void)
{
	uint8_t test_buff[128];

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

	ExtFlash_PowerUp_Expect();
	ExtFlash_Write_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_NVDS_WRITE_ERROR\n");
	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_Write_ExpectAnyArgsAndReturn(true);
	ExtFlash_Write_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_NVDS_WRITE_ERROR\n");
	res = LCS_save_data(1,test_buff,10);
	TEST_ASSERT_FALSE(res);

	modules_info_list_g.list_of_module_infos_g[0].in_use = true;

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_Write_ExpectAnyArgsAndReturn(true);
	ExtFlash_Write_ExpectAnyArgsAndReturn(true);
	ExtFlash_Write_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);


}


void test_LCS_save_data_ValidWriting(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	uint16_t fake_size1 = 10;
	uint8_t fake_data1[fake_size1];
	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	modules_info_list_g.last_valid_offset = 500;


	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

	bool res = LCS_save_data(LCS_MODULE_APP,fake_data1,fake_size1);
	TEST_ASSERT_TRUE(res);
	uint32_t offset = sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(fake_data1,&fake_sector[offset+500],fake_size1);

	TEST_ASSERT_TRUE(modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use);
	TEST_ASSERT_EQUAL(500,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset);
	TEST_ASSERT_EQUAL(fake_size1,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(500 + fake_size1 + sizeof(LCS_module_header_t),modules_info_list_g.last_valid_offset);

}

void test_LCS_save_data_TableCRCIsNotUpdatedOnFail(void)
{
	modules_info_list_g.validation_crc = 5;
	lcs_is_initiated = false;
	uint8_t test_buff[128];
	log_expect_severity_and_text(HWTP_SYS_LOG_SEVERITY_ERROR,"LCS_ERR_NOT_INITIATED\n");
	bool res = LCS_save_data(0,test_buff,1);
	TEST_ASSERT_FALSE(res);
	set_is_init_flag_on_setup = true;

	TEST_ASSERT_EQUAL(5,modules_info_list_g.validation_crc);
}

void test_LCS_save_data_TableCRCIsUpdatedOnPass(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	modules_info_list_g.validation_crc = 55;
	uint16_t new_crc = 123;

	uint16_t fake_size1 = 10;
	uint8_t fake_data1[fake_size1];
	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	modules_info_list_g.last_valid_offset = 500;


	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(new_crc);

	bool res = LCS_save_data(LCS_MODULE_APP,fake_data1,fake_size1);
	TEST_ASSERT_TRUE(res);
	uint32_t offset = sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(fake_data1,&fake_sector[offset+500],fake_size1);

	TEST_ASSERT_TRUE(modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use);
	TEST_ASSERT_EQUAL(500,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset);
	TEST_ASSERT_EQUAL(fake_size1,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(500 + fake_size1 + sizeof(LCS_module_header_t),modules_info_list_g.last_valid_offset);

	TEST_ASSERT_EQUAL(new_crc,modules_info_list_g.validation_crc);

}


void test_LCS_save_data_ValidWriting3Times(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	uint8_t* data1 = NULL;
	LCS_module_header_t header1 = create_header_and_chunk(&data1,1);


	bool res;
	uint32_t offset = 0;
	uint32_t of2,of3 = 0;

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	res = LCS_save_data(header1.module_id,data1,header1.module_data_size);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(header1.module_data_size,modules_info_list_g.list_of_module_infos_g[header1.module_id].module_data_size);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[header1.module_id].latest_offset);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header1.module_id].in_use);
	TEST_ASSERT_EQUAL_MEMORY(&header1,&fake_sector[offset],sizeof(LCS_module_header_t));
	offset += sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(data1,&fake_sector[offset],header1.module_data_size);

	offset += header1.module_data_size;
	of2 = offset;

	uint8_t* data2 = NULL;
	LCS_module_header_t header2 = create_header_and_chunk(&data2,2);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(2);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	res = LCS_save_data(header2.module_id,data2,header2.module_data_size);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(header2.module_data_size,modules_info_list_g.list_of_module_infos_g[header2.module_id].module_data_size);
	TEST_ASSERT_EQUAL(of2,modules_info_list_g.list_of_module_infos_g[header2.module_id].latest_offset);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header2.module_id].in_use);
	TEST_ASSERT_EQUAL_MEMORY(&header2,&fake_sector[offset],sizeof(LCS_module_header_t));
	offset += sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(data2,&fake_sector[offset],header2.module_data_size);

	offset += header2.module_data_size;
	of3 = offset;

	uint8_t* data3 = NULL;
	LCS_module_header_t header3 = create_header_and_chunk(&data3,3);


	CRC16_kermit_table_ExpectAnyArgsAndReturn(3);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	res = LCS_save_data(header3.module_id,data3,header3.module_data_size);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(header3.module_data_size,modules_info_list_g.list_of_module_infos_g[header3.module_id].module_data_size);
	TEST_ASSERT_EQUAL(of3,modules_info_list_g.list_of_module_infos_g[header3.module_id].latest_offset);
	TEST_ASSERT_EQUAL(1,modules_info_list_g.list_of_module_infos_g[header3.module_id].in_use);
	TEST_ASSERT_EQUAL_MEMORY(&header3,&fake_sector[offset],sizeof(LCS_module_header_t));
	offset += sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(data3,&fake_sector[offset],header3.module_data_size);


}


void test_LCS_save_data_OldDataIsSetUnavailable(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	uint16_t fake_size1 = 10;
	uint16_t fake_size2 = 10;
	uint8_t fake_data1[fake_size1];
	uint8_t fake_data2[fake_size1];
	uint32_t fake_data_1 = 0;
	uint32_t fake_data_2 = 0;

	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	for(i = 0; i < fake_size2; i++ )
	{
		fake_data2[i] = i+2;
	}


	bool res;
	uint32_t offset = 0;
	uint32_t of1 = 0;

	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	res = LCS_save_data(LCS_MODULE_APP,fake_data1,fake_size1);
	TEST_ASSERT_TRUE(res);
	offset += sizeof(LCS_module_header_t) + fake_size1;
	of1 = offset;

	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_2);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	res = LCS_save_data(LCS_MODULE_APP,fake_data2,fake_size1);
	TEST_ASSERT_TRUE(res);
	offset += sizeof(LCS_module_header_t) + fake_size1;

	uint32_t d0_flag_offset = sizeof(LCS_module_header_t) - sizeof(uint8_t);
	uint32_t d1_flag_offset = of1 + sizeof(LCS_module_header_t) - sizeof(uint8_t);

	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(offset,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_EQUAL(of1,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset);
	TEST_ASSERT_EQUAL(0x00,fake_sector[d0_flag_offset]);
	TEST_ASSERT_EQUAL(0xFF,fake_sector[d1_flag_offset]);

}


void test_LCS_save_data_ValidWritingSameModule3Times(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	uint16_t fake_size1 = 10;
	uint8_t fake_data1[fake_size1];
	uint8_t fake_data2[fake_size1];
	uint8_t fake_data3[fake_size1];
	uint32_t fake_data_1 = 0;
	uint32_t fake_data_2 = 0;
	uint32_t fake_data_3 = 0;

	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data2[i] = i+2;
	}

	for(i = 0; i < fake_size1; i++ )
	{
		fake_data3[i] = i+3;
	}

	/// create fake headers
	LCS_module_header_t header1 = {0};
	LCS_module_header_t header2 = {0};
	LCS_module_header_t header3 = {0};


	header1.module_data_size = fake_size1;
	header1.module_data_crc = fake_data_1;
	header1.module_id = LCS_MODULE_APP;
	header1.module_data_active = 0xFF;

	header2.module_data_size = fake_size1;
	header2.module_data_crc = fake_data_2;
	header2.module_id = LCS_MODULE_APP;
	header2.module_data_active = 0xFF;

	header3.module_data_size = fake_size1;
	header3.module_data_crc = fake_data_3;
	header3.module_id = LCS_MODULE_APP;
	header3.module_data_active = 0xFF;

	bool res;
	uint32_t offset = 0;
	uint32_t of1 = 0;

	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	uint32_t d0_flag_offset = sizeof(LCS_module_header_t) - sizeof(uint8_t);

	res = LCS_save_data(LCS_MODULE_APP,fake_data1,fake_size1);
	TEST_ASSERT_TRUE(res);
	offset += sizeof(LCS_module_header_t) + fake_size1;
	uint32_t d1_flag_offset = offset + sizeof(LCS_module_header_t) - sizeof(uint8_t);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_2);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	res = LCS_save_data(LCS_MODULE_APP,fake_data2,fake_size1);
	TEST_ASSERT_TRUE(res);
	offset += sizeof(LCS_module_header_t) + fake_size1;
	uint32_t d2_flag_offset = offset + sizeof(LCS_module_header_t) - sizeof(uint8_t);

	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_3);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	res = LCS_save_data(LCS_MODULE_APP,fake_data3,fake_size1);
	TEST_ASSERT_TRUE(res);
	of1 = offset;
	offset += sizeof(LCS_module_header_t) + fake_size1;


	TEST_ASSERT_EQUAL(1,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(offset,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_EQUAL(of1,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset);

	TEST_ASSERT_EQUAL(0x00,fake_sector[d0_flag_offset]);
	TEST_ASSERT_EQUAL(0x00,fake_sector[d1_flag_offset]);
	TEST_ASSERT_EQUAL(0xFF,fake_sector[d2_flag_offset]);

}


void test_LCS_save_data_clean_old_data_ReadFail(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);

	modules_info_list_g.last_valid_offset = 256*16 - 5;
	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[0].in_use = true;

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);

}

void test_LCS_save_data_clean_old_data_NoActiveModules(void)
{
	modules_info_list_g.last_valid_offset = EXT_FLASH_SECTOR_SIZE;
	uint8_t test_buff[128];

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);
}
void test_LCS_save_data_clean_old_data_EraseFailed(void)
{
	//ExtFlash_Erase_StubWithCallback(fake_erase);

	modules_info_list_g.last_valid_offset = EXT_FLASH_SECTOR_SIZE;
	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[0].in_use = true;

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&good_header,sizeof(good_header));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Erase_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);

}

void test_LCS_save_data_clean_old_data_WriteFailed(void)
{
	//ExtFlash_Write_StubWithCallback(fake_write);
	//ExtFlash_Erase_StubWithCallback(fake_erase);

	modules_info_list_g.last_valid_offset = EXT_FLASH_SECTOR_SIZE;
	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[0].in_use = true;

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&good_header,sizeof(good_header));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Erase_ExpectAnyArgsAndReturn(true);
	ExtFlash_Write_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);

}

void test_LCS_save_data_clean_old_data_Succsess(void)
{
	ExtFlash_Read_StubWithCallback(fake_read);
	ExtFlash_Write_StubWithCallback(fake_write);
	ExtFlash_Erase_StubWithCallback(fake_erase);

	modules_info_list_g.last_valid_offset = EXT_FLASH_SECTOR_SIZE;
	uint32_t expected_offset = 0;

	/// create fake data

	uint16_t fake_size1 = 10;
	uint16_t fake_size2 = 15;
	uint16_t fake_size3 = 20;
	uint16_t fake_size4 = 5;
	uint8_t fake_data1[fake_size1];
	uint8_t fake_data2[fake_size2];
	uint8_t fake_data3[fake_size3];
	uint8_t fake_data4[fake_size4];


	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	for(i = 0; i < fake_size2; i++ )
	{
		fake_data2[i] = i+2;
	}

	for(i = 0; i < fake_size3; i++ )
	{
		fake_data3[i] = i+3;
	}
	for(i = 0; i < fake_size4; i++ )
	{
		fake_data4[i] = i+5;
	}

	/// create fake headers
	LCS_module_header_t header1 = {0};
	LCS_module_header_t header2 = {0};
	LCS_module_header_t header3 = {0};

	header1.magic_number = 0xAABB;
	header1.module_data_size = fake_size1;
	header1.module_id = LCS_MODULE_APP;
	header1.module_data_active = 0;

	header2.magic_number = 0xAABB;
	header2.module_data_size = fake_size2;
	header2.module_id = LCS_MODULE_ENCODER;
	header2.module_data_active = 0;

	header3.magic_number = 0xAABB;
	header3.module_data_size = fake_size3;
	header3.module_id = LCS_MODULE_RTCM;
	header3.module_data_active = 0;

	/// push data to "NVDS"
	uint32_t offset = 0;
	uint32_t of1,of2,of3;
	memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
	of1 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data1,fake_size1);
	offset += fake_size1;

	memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
	of2 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data2,fake_size2);
	offset += fake_size2;

	memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
	of3 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data3,fake_size3);
	offset += fake_size3;


	/// add list information
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = of1;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = fake_size1;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset = of2;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = fake_size2;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].latest_offset = of3;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].module_data_size = fake_size3;

	modules_info_list_g.num_of_active_modules = 3;

	/// push data second time
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] += i+10;
	}
	for(i = 0; i < fake_size2; i++ )
	{
		fake_data2[i] += i+20;
	}

	for(i = 0; i < fake_size3; i++ )
	{
		fake_data3[i] += i+30;
	}

	header1.module_data_active = 0xFF;
	header2.module_data_active = 0xFF;
	header3.module_data_active = 0xFF;


	memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
	of1 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data1,fake_size1);
	offset += fake_size1;

	memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
	of2 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data2,fake_size2);
	offset += fake_size2;

	memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
	of3 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data3,fake_size3);
	offset += fake_size3;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = of1;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset = of2;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].latest_offset = of3;

	expected_offset = fake_size1 + fake_size2 + fake_size3 + fake_size4 + 4*sizeof(LCS_module_header_t);

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	SYS_LOG_write_ExpectAnyArgs();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

//	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
//	ExtFlash_PowerUp_Expect();
//	ExtFlash_PowerDown_Expect();
//	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	bool res = LCS_save_data(LCS_MODEM_MODULE,fake_data4,fake_size4);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(4,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);

	uint32_t new_of1 = sizeof(LCS_module_header_t) + modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset ;
	uint32_t new_of2 = sizeof(LCS_module_header_t) + modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset;
	uint32_t new_of3 = sizeof(LCS_module_header_t) + modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].latest_offset;


	TEST_ASSERT_EQUAL_MEMORY(fake_data1,&fake_sector[new_of1],fake_size1);
	TEST_ASSERT_EQUAL_MEMORY(fake_data2,&fake_sector[new_of2],fake_size2);
	TEST_ASSERT_EQUAL_MEMORY(fake_data3,&fake_sector[new_of3],fake_size3);

}

void test_LCS_save_data_clean_old_data_InActivedata(void)
{
	ExtFlash_Read_StubWithCallback(fake_read);
	ExtFlash_Write_StubWithCallback(fake_write);
	ExtFlash_Erase_StubWithCallback(fake_erase);

		modules_info_list_g.last_valid_offset = EXT_FLASH_SECTOR_SIZE - sizeof(LCS_module_header_t) +1;
		uint32_t expected_offset = 0;

		/// create fake data

		uint16_t fake_size1 = 10;
		uint16_t fake_size2 = 15;
		uint16_t fake_size3 = 20;
		uint16_t fake_size4 = 5;
		uint8_t fake_data1[fake_size1];
		uint8_t fake_data2[fake_size2];
		uint8_t fake_data3[fake_size3];
		uint8_t fake_data4[fake_size4];


		int i = 0;
		for(i = 0; i < fake_size1; i++ )
		{
			fake_data1[i] = i+1;
		}
		for(i = 0; i < fake_size2; i++ )
		{
			fake_data2[i] = i+2;
		}

		for(i = 0; i < fake_size3; i++ )
		{
			fake_data3[i] = i+3;
		}
		for(i = 0; i < fake_size4; i++ )
		{
			fake_data4[i] = i+5;
		}

		/// create fake headers
		LCS_module_header_t header1 = {0};
		LCS_module_header_t header2 = {0};
		LCS_module_header_t header3 = {0};

		header1.magic_number = 0xAABB;
		header1.module_data_size = fake_size1;
		header1.module_id = LCS_MODULE_APP;
		header1.module_data_active = 0xFF;

		header2.magic_number = 0xAABB;
		header2.module_data_size = fake_size2;
		header2.module_id = LCS_MODULE_ENCODER;
		header2.module_data_active = 0;

		header3.magic_number = 0xAABB;
		header3.module_data_size = fake_size3;
		header3.module_id = LCS_MODULE_RTCM;
		header3.module_data_active = 0xFF;

		/// push data to "NVDS"
		uint32_t offset = 0;
		uint32_t of1,of2,of3;
		memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
		of1 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data1,fake_size1);
		offset += fake_size1;

		memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
		of2 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data2,fake_size2);
		offset += fake_size2;

		memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
		of3 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data3,fake_size3);
		offset += fake_size3;


		/// add list information
		modules_info_list_g.list_of_module_infos_g[1].in_use = true;
		modules_info_list_g.list_of_module_infos_g[1].latest_offset = of1;
		modules_info_list_g.list_of_module_infos_g[1].module_data_size = fake_size1;

		modules_info_list_g.list_of_module_infos_g[2].in_use = true;
		modules_info_list_g.list_of_module_infos_g[2].latest_offset = of2;
		modules_info_list_g.list_of_module_infos_g[2].module_data_size = fake_size2;

		modules_info_list_g.list_of_module_infos_g[3].in_use = true;
		modules_info_list_g.list_of_module_infos_g[3].latest_offset = of3;
		modules_info_list_g.list_of_module_infos_g[3].module_data_size = fake_size3;

		modules_info_list_g.num_of_active_modules = 3;

		/// push data second time
		for(i = 0; i < fake_size1; i++ )
		{
			fake_data1[i] += i+1;
		}
		for(i = 0; i < fake_size2; i++ )
		{
			fake_data2[i] += i+2;
		}

		for(i = 0; i < fake_size3; i++ )
		{
			fake_data3[i] += i+3;
		}

		memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
		of1 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data1,fake_size1);
		offset += fake_size1;

		memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
		of2 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data2,fake_size2);
		offset += fake_size2;

		memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
		of3 = offset;
		offset += sizeof(LCS_module_header_t);
		memcpy(&fake_sector[offset],fake_data3,fake_size3);
		offset += fake_size3;

		modules_info_list_g.list_of_module_infos_g[1].latest_offset = of1;
		modules_info_list_g.list_of_module_infos_g[2].latest_offset = of2;
		modules_info_list_g.list_of_module_infos_g[3].latest_offset = of3;

		expected_offset = fake_size1  + fake_size3 + fake_size4 + 3*sizeof(LCS_module_header_t);

		SYS_LOG_write_ExpectAnyArgs();
		ExtFlash_PowerUp_Expect();
		ExtFlash_PowerDown_Expect();
		CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
		SYS_LOG_write_ExpectAnyArgs();

		CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
		ExtFlash_PowerUp_Expect();
		ExtFlash_PowerDown_Expect();
		CRC16_kermit_table_ExpectAnyArgsAndReturn(1);

		bool res = LCS_save_data(0,fake_data4,fake_size4);
		TEST_ASSERT_TRUE(res);
		TEST_ASSERT_EQUAL(3,modules_info_list_g.num_of_active_modules);
		TEST_ASSERT_EQUAL(expected_offset,modules_info_list_g.last_valid_offset);
}


void test_LCS_read_data_NameOutOfBounds(void)
{

	uint8_t test_buff[128];
	uint8_t catch_size = 0;

	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(0xFF,test_buff,100,&catch_size);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(catch_size,0);

}

void test_LCS_read_data_ModuleUnused(void)
{

	uint8_t test_buff[128];
	uint8_t catch_size = 0;
	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,100,&catch_size);

	/// if the module not registered, we expect false on return and the return size same as provided
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(catch_size,100);
}

void test_LCS_read_data_ExpectedSizeOverflow_Failed(void)
{
	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	uint32_t expected_size = 128 - sizeof(LCS_module_header_t) + 1;
	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_ModuleTableOffsetOverflow(void)
{
	uint8_t test_buff[128];
	modules_info_list_g.last_valid_offset = 100;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = 101;
	uint32_t expected_size = 128 - sizeof(LCS_module_header_t) + 1;
	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_ModuleTableSizeOverflow(void)
{
	uint8_t test_buff[128];
	modules_info_list_g.last_valid_offset = 100;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = 99;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 127;
	uint32_t expected_size = 128 - sizeof(LCS_module_header_t) + 1;
	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}


void test_LCS_read_data_ExpectedSizeVaryFromTheSavedOne(void)
{

	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header = {
			.magic_number = 0xAABB,
			.module_data_size = 5,
			.module_data_crc= 1,
			.module_id = LCS_MODULE_APP,
			.module_data_active = 0xFF};


	uint32_t expected_size = 10;

	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);

	expected_size = 5;
	read_header.module_data_size = 7;

	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header,sizeof(read_header));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(1);
	SYS_LOG_write_ExpectAnyArgs();


	res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_FailOnReading(void)
{
	uint8_t test_buff[128];

	LCS_module_header_t read_header = {
			.module_data_size = 50,
			.module_data_crc= 1,
			.module_id = LCS_MODULE_APP,
			.module_data_active = 0xFF};

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 50;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,50,&dummy_val);
	TEST_ASSERT_EQUAL(dummy_val,0);
	TEST_ASSERT_FALSE(res);

	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header,sizeof(read_header));
	ExtFlash_Read_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_read_data(LCS_MODULE_APP,test_buff,50,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);


}

void test_LCS_read_data_FailOnWrong(void)
{

	uint8_t test_buff[128];
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header = {
			.module_data_size = 5,
			.module_data_crc= 5,
			.module_id = LCS_MODULE_APP,
			.module_data_active = 0xFF};

	uint32_t expected_size = 5;


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header,sizeof(read_header));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,expected_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_FailOnHeaderDataSize(void)
{

	uint8_t test_buff[128];

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = 10;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header1 = {
			.magic_number = 0xAABB,
			.module_data_size = 5,
			.module_data_crc= 5,
			.module_id = LCS_MODULE_ENCODER,
			.module_data_active = 0xFF};


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header1,sizeof(LCS_module_header_t));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(read_header1.module_data_crc);
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,read_header1.module_data_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_FailOnHeaderDataMagicNuber(void)
{

	uint8_t test_buff[128];

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header1 = {
			.magic_number = 0xFF,
			.module_data_size = 5,
			.module_data_crc= 5,
			.module_id = LCS_MODULE_ENCODER,
			.module_data_active = 0xFF};


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header1,sizeof(LCS_module_header_t));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(read_header1.module_data_crc);
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_read_data(LCS_MODULE_ENCODER,test_buff,read_header1.module_data_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_FailOnHeaderDataModuleID(void)
{

	uint8_t test_buff[128];

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = 10;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header1 = {
			.magic_number = 0xAABB,
			.module_data_size = 5,
			.module_data_crc= 5,
			.module_id = LCS_MODULE_ENCODER,
			.module_data_active = 0xFF};


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header1,sizeof(LCS_module_header_t));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(read_header1.module_data_crc);
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,read_header1.module_data_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_FailOnHeaderDataInactive(void)
{

	uint8_t test_buff[128];

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = 5;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;

	LCS_module_header_t read_header1 = {
			.magic_number = 0xAABB,
			.module_data_size = 5,
			.module_data_crc= 5,
			.module_id = LCS_MODULE_APP,
			.module_data_active = 0};


	ExtFlash_PowerUp_Expect();
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_Read_ReturnMemThruPtr_pdst((uint8_t*)&read_header1,sizeof(LCS_module_header_t));
	ExtFlash_Read_ExpectAnyArgsAndReturn(true);
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(read_header1.module_data_crc);
	SYS_LOG_write_ExpectAnyArgs();

	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,read_header1.module_data_size,&dummy_val);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(dummy_val,0);
}

void test_LCS_read_data_ReadSucsessfully3Records(void)
{
	ExtFlash_Read_StubWithCallback(fake_read);
	uint8_t test_buff1[128];
	uint8_t test_buff2[128];
	uint8_t test_buff3[128];

	/// create fake data

	uint16_t fake_size1 = 10;
	uint16_t fake_size2 = 10;
	uint16_t fake_size3 = 10;
	uint8_t fake_data1[fake_size1];
	uint8_t fake_data2[fake_size2];
	uint8_t fake_data3[fake_size3];
	uint32_t fake_data_1 = 1;
	uint32_t fake_data_2 = 2;
	uint32_t fake_data_3 = 3;

	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	for(i = 0; i < fake_size2; i++ )
	{
		fake_data2[i] = i+2;
	}

	for(i = 0; i < fake_size3; i++ )
	{
		fake_data3[i] = i+3;
	}


	/// create fake headers
	LCS_module_header_t header1 = {0};
	LCS_module_header_t header2 = {0};
	LCS_module_header_t header3 = {0};


	header1.magic_number = 0xAABB;
	header1.module_data_size = fake_size1;
	header1.module_data_crc= fake_data_1;
	header1.module_id = LCS_MODULE_APP;
	header1.module_data_active = 0xFF;

	header2.magic_number = 0xAABB;
	header2.module_data_size = fake_size2;
	header2.module_data_crc= fake_data_2;
	header2.module_id = LCS_MODULE_ENCODER;
	header2.module_data_active = 0xFF;

	header3.magic_number = 0xAABB;
	header3.module_data_size = fake_size3;
	header3.module_data_crc= fake_data_3;
	header3.module_id = LCS_MODULE_RTCM;
	header3.module_data_active = 0xFF;

	/// push data to "NVDS"
	uint32_t offset = 0;
	uint32_t of1,of2,of3;
	memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
	of1 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data1,fake_size1);
	offset += fake_size1;
	memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
	of2 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data2,fake_size2);
	offset += fake_size2;

	memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
	of3 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data3,fake_size3);
	offset += fake_size3;


	/// add list information
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = of1;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = fake_size1;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset = of2;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = fake_size2;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].latest_offset = of3;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].module_data_size = fake_size3;

	modules_info_list_g.last_valid_offset = offset;

	/// read
	bool res;
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_1);
	res = LCS_read_data(LCS_MODULE_APP,test_buff1,fake_size1,&dummy_val);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(fake_data1,test_buff1,fake_size1);
	TEST_ASSERT_EQUAL(fake_size1,dummy_val);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_2);

	res = LCS_read_data(LCS_MODULE_ENCODER,test_buff2,fake_size2,&dummy_val);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(fake_data2,test_buff2,fake_size2);
	TEST_ASSERT_EQUAL(fake_size2,dummy_val);

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(fake_data_3);
	res = LCS_read_data(LCS_MODULE_RTCM,test_buff3,fake_size3,&dummy_val);
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(fake_size3,dummy_val);
	TEST_ASSERT_EQUAL_UINT8_ARRAY(fake_data3,test_buff3,fake_size3);

}


void test_LCS_erase_module_data_NameOutOfBounds(void)
{
	/// read
	bool res;
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_erase_module_data(LCS_MODULES_TOTAL + 1);
	TEST_ASSERT_FALSE(res);
}

void test_LCS_erase_module_data_ModuleUnUsed(void)
{
	/// read
	bool res;
	SYS_LOG_write_Expect(HWTP_SYS_LOG_MODULE_LCS,HWTP_SYS_LOG_SEVERITY_WARNING," ");
	SYS_LOG_write_IgnoreArg_msg();
	res = LCS_erase_module_data(LCS_MODEM_MODULE);
	TEST_ASSERT_FALSE(res);
}

void test_LCS_erase_module_data_FailedToWrite(void)
{
	/// read
	bool res;
	modules_info_list_g.list_of_module_infos_g[LCS_MODEM_MODULE].in_use = true;
	modules_info_list_g.num_of_active_modules = 1;
	ExtFlash_PowerUp_Expect();
	ExtFlash_Write_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();

	res = LCS_erase_module_data(LCS_MODEM_MODULE);
	TEST_ASSERT_FALSE(res);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
}

void test_LCS_erase_module_data_SucsessErase(void)
{
	ExtFlash_Write_StubWithCallback(fake_write);
	ExtFlash_Read_StubWithCallback(fake_read);
	//16_kermit_table_StubWithCallback(16_kermit_table);

	uint16_t fake_size = 10;
	uint8_t test_buff[128];
	uint8_t fake_data[fake_size];
	uint32_t fake_data_ = 0;
	/// create fake data
	for(int i = 0; i < fake_size; i++ )
	{
		fake_data[i] = i;
	}
	//fake_data_ = 16_kermit_table(16_kermit_table_INIT_VALUE,fake_data,fake_size,true);
	/// create fake data
	LCS_module_header_t header1 = {0};
	header1.module_data_size = 10;
	header1.module_data_crc= fake_data_;
	header1.module_id = LCS_MODULE_APP;
	header1.module_data_active = 0xFF;

	/// push data to "NVDS"
	uint32_t offset = 0;
	memcpy(&fake_sector[0],(uint8_t*)&header1,sizeof(LCS_module_header_t));
	memcpy(&fake_sector[sizeof(LCS_module_header_t)],fake_data,fake_size);
	/// add list information
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = 0;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = fake_size;

	bool res;

	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	res = LCS_erase_module_data(LCS_MODULE_APP);
	TEST_ASSERT_TRUE(res);
	/// module not used
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_read_data(LCS_MODULE_APP,test_buff,100,&dummy_val);
	TEST_ASSERT_FALSE(res);

	uint8_t saved_flag = fake_sector[sizeof(LCS_module_header_t) - sizeof(uint8_t)];
	TEST_ASSERT_EQUAL(0,saved_flag);
}


void test_LCS_save_data_try_to_write_befor_init_Fails(void)
{
	set_is_init_flag_on_setup = false;
	setUp();
	uint8_t test_buff[128];
	SYS_LOG_write_Expect(HWTP_SYS_LOG_MODULE_LCS,HWTP_SYS_LOG_SEVERITY_ERROR," ");
	SYS_LOG_write_IgnoreArg_msg();
	bool res = LCS_save_data(0,test_buff,10);
	TEST_ASSERT_FALSE(res);
	set_is_init_flag_on_setup = true;
}

void test_LCS_read_data_try_to_read_befor_init_Fails(void)
{
	set_is_init_flag_on_setup = false;
	setUp();
	uint8_t test_buff[128];
	SYS_LOG_write_Expect(HWTP_SYS_LOG_MODULE_LCS,HWTP_SYS_LOG_SEVERITY_ERROR," ");
	SYS_LOG_write_IgnoreArg_msg();
	bool res = LCS_read_data(LCS_MODULE_APP,test_buff,50,&dummy_val);
	TEST_ASSERT_FALSE(res);
	set_is_init_flag_on_setup = true;
}

void test_LCS_erase_data_try_to_erase_befor_init_Fails(void)
{
	/// read
	set_is_init_flag_on_setup = false;
	setUp();

	bool res;
	SYS_LOG_write_Expect(HWTP_SYS_LOG_MODULE_LCS,HWTP_SYS_LOG_SEVERITY_ERROR," ");
	SYS_LOG_write_IgnoreArg_msg();

	res = LCS_erase_module_data(LCS_MODEM_MODULE);
	TEST_ASSERT_FALSE(res);
	set_is_init_flag_on_setup = true;

}

void test_LCS_erase_all_FailedToErase(void)
{
	bool res;
	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_Erase_ExpectAnyArgsAndReturn(false);
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_erase_all();
	TEST_ASSERT_FALSE(res);

}

void test_LCS_erase_all_Success(void)
{
	bool res;
	ExtFlash_Erase_StubWithCallback(fake_erase);

	/// create fake data

	uint16_t fake_size1 = 10;
	uint16_t fake_size2 = 15;
	uint16_t fake_size3 = 20;
	uint16_t fake_size4 = 5;
	uint8_t fake_data1[fake_size1];
	uint8_t fake_data2[fake_size2];
	uint8_t fake_data3[fake_size3];
	uint8_t fake_data4[fake_size4];


	int i = 0;
	for(i = 0; i < fake_size1; i++ )
	{
		fake_data1[i] = i+1;
	}
	for(i = 0; i < fake_size2; i++ )
	{
		fake_data2[i] = i+2;
	}

	for(i = 0; i < fake_size3; i++ )
	{
		fake_data3[i] = i+3;
	}
	for(i = 0; i < fake_size4; i++ )
	{
		fake_data4[i] = i+5;
	}

	/// create fake headers
	LCS_module_header_t header1 = {0};
	LCS_module_header_t header2 = {0};
	LCS_module_header_t header3 = {0};

	header1.module_data_size = fake_size1;
	header1.module_id = LCS_MODULE_APP;
	header1.module_data_active = 0xFF;

	header2.module_data_size = fake_size2;
	header2.module_id = LCS_MODULE_ENCODER;
	header2.module_data_active = 0xFF;

	header3.module_data_size = fake_size3;
	header3.module_id = LCS_MODULE_RTCM;
	header3.module_data_active = 0xFF;

	/// push data to "NVDS"
	uint32_t offset = 0;
	uint32_t of1,of2,of3;
	memcpy(&fake_sector[offset],(uint8_t*)&header1,sizeof(LCS_module_header_t));
	of1 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data1,fake_size1);
	offset += fake_size1;

	memcpy(&fake_sector[offset],(uint8_t*)&header2,sizeof(LCS_module_header_t));
	of2 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data2,fake_size2);
	offset += fake_size2;

	memcpy(&fake_sector[offset],(uint8_t*)&header3,sizeof(LCS_module_header_t));
	of3 = offset;
	offset += sizeof(LCS_module_header_t);
	memcpy(&fake_sector[offset],fake_data3,fake_size3);
	offset += fake_size3;


	/// add list information
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].latest_offset = of1;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].module_data_size = fake_size1;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset = of2;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].module_data_size = fake_size2;

	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].in_use = true;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].latest_offset = of3;
	modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].module_data_size = fake_size3;

	modules_info_list_g.num_of_active_modules = 3;
	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(55);
	res = LCS_erase_all();
	TEST_ASSERT_TRUE(res);

	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_APP].in_use);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_ENCODER].latest_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.list_of_module_infos_g[LCS_MODULE_RTCM].module_data_size);


	TEST_ASSERT_EQUAL(0,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(55,modules_info_list_g.validation_crc);




}

/// Function to dynamically allocate and fill headers and payloads





/// Function to free the allocated payloads
void free_payloads(uint8_t **payloads, size_t total_chunks) {
    for (size_t i = 0; i < total_chunks; i++) {
        free(payloads[i]);
    }
    free(payloads);
}

void test_Full_(void)
{


	bool res;
	ExtFlash_Read_StubWithCallback(fake_read);
	ExtFlash_Write_StubWithCallback(fake_write);
	ExtFlash_Erase_StubWithCallback(fake_erase);

	LCS_module_header_t *headers = NULL;
	uint8_t **payloads = NULL;
	size_t total_writings = 0;
	size_t total_size = 0;
	LCS_info_list_t list_to_compare;
	uint32_t idxs_of_latest_data[LCS_MODULES_TOTAL];

	memset(&list_to_compare,0,sizeof(LCS_info_list_t));

	// Seed random number generator
	srand((unsigned int)5253523);

	// Fill headers and payloads
	fill_headers_and_payloads(&headers, &payloads, &total_writings, &total_size, &list_to_compare, idxs_of_latest_data);

	// Print headers and payloads for verification


	for (size_t i = 0; i < total_writings; i++) {

		printf("Header %zu: module_id=%d, data_size=%u, active=%u\n",
			   i, headers[i].module_id, headers[i].module_data_size, headers[i].module_data_active);
	}

	modules_info_list_g.validation_crc = 0;
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	SYS_LOG_write_ExpectAnyArgs();
	res = LCS_init();
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.last_valid_offset);
	TEST_ASSERT_EQUAL(0,modules_info_list_g.num_of_active_modules);

	uint8_t validation_array[4096];
	memset(validation_array,0xFF,4096);

	uint8_t validation_array2[4096];
	memset(validation_array2,0xFF,4096);


	int off = 0;

	//PART 1 - USING SAVE API VALIDATE THE ALL THE DATA IS SAVED AS EXPECTED

	for (size_t i = 0; i < total_writings; i++) {

		//printf("Offset : %d\n",off);
		// Add a second array for the validation
		memcpy(&validation_array[off],(uint8_t*)&(headers[i]),sizeof(LCS_module_header_t));
		off += sizeof(LCS_module_header_t);
		memcpy(&validation_array[off],(uint8_t*)&(payloads[i]), headers[i].module_data_size);
		off += headers[i].module_data_size;

		CRC16_kermit_table_ExpectAnyArgsAndReturn(headers[i].module_data_crc);
		ExtFlash_PowerUp_Expect();
		ExtFlash_PowerDown_Expect();
		CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
		res = LCS_save_data(headers[i].module_id,(uint8_t*)&(payloads[i]),headers[i].module_data_size);
		TEST_ASSERT_TRUE(res);
	}

	TEST_ASSERT_EQUAL_MEMORY(validation_array,fake_sector,4096);

	// PART 2 - USING READ API VALIDATE THE ALL THE DATA IS READED AS EXPECTED (LATEST WRITINGS)

	for(int i = 0; i < LCS_MODULES_TOTAL; i++)
	{
		uint32_t expected_data_size = 0;
		uint8_t temp_holder[128];

		ExtFlash_PowerUp_Expect();
		ExtFlash_PowerDown_Expect();
		CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);

		res = LCS_read_data(i,temp_holder,
				list_to_compare.list_of_module_infos_g[i].module_data_size,&expected_data_size);

		TEST_ASSERT_EQUAL_MEMORY(temp_holder,&payloads[idxs_of_latest_data[i]],expected_data_size);

	}


	// PART 3 - USING READ RESET & INIT VALIDATE THE ALL THE DATA IS RESTORED AS EXPECTED
	erase_sector_on_setup = false;
	setUp();
	list_to_compare.validation_crc = 0xAABB;
	CRC16_kermit_table_IgnoreAndReturn(0xAABB);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_Ignore();
	res = LCS_init();
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(modules_info_list_g.last_valid_offset,total_size);
	TEST_ASSERT_EQUAL_MEMORY(validation_array,fake_sector,4096);
	TEST_ASSERT_EQUAL_MEMORY(&list_to_compare,&modules_info_list_g,sizeof(modules_info_list_g));

	erase_sector_on_setup = true;

	CRC16_kermit_table_StopIgnore();


	// PART 4 - USING READ API VALIDATE THE ALL TEH DATA IS READED AS EXPECTED AFTR THE RESET

	for(int i = 0; i < LCS_MODULES_TOTAL; i++)
	{
		uint32_t expected_data_size = 0;
		uint8_t temp_holder[128];

		ExtFlash_PowerUp_Expect();
		ExtFlash_PowerDown_Expect();
		CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);

		res = LCS_read_data(i,temp_holder,
				list_to_compare.list_of_module_infos_g[i].module_data_size,&expected_data_size);

		TEST_ASSERT_EQUAL_MEMORY(temp_holder,&payloads[idxs_of_latest_data[i]],expected_data_size);

	}

	// PART 5 - ERASE A MODULE, RESET, and USING READ API VALIDATE THE ALL THE DATA IS READED AS EXPECTED AFTER THE RESET
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	res = LCS_erase_module_data(LCS_MODULE_APP);
	list_to_compare.num_of_active_modules -= 1;
	memset(&list_to_compare.list_of_module_infos_g[LCS_MODULE_APP],0,sizeof(LCS_module_info_t));

	TEST_ASSERT_TRUE(res);
	erase_sector_on_setup = false;
	setUp();
	CRC16_kermit_table_IgnoreAndReturn(0xAABB);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_Ignore();
	res = LCS_init();
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL(modules_info_list_g.last_valid_offset,total_size);
	TEST_ASSERT_EQUAL_MEMORY(&list_to_compare,&modules_info_list_g,sizeof(modules_info_list_g));
	CRC16_kermit_table_StopIgnore();

	for(int i = 0; i < LCS_MODULES_TOTAL; i++)
	{
		uint32_t expected_data_size = 0;
		uint8_t temp_holder[128];

		if(i == LCS_MODULE_APP)
		{
			uint8_t catch_size = 0;
			SYS_LOG_write_ExpectAnyArgs();
			bool res = LCS_read_data(LCS_MODULE_APP,temp_holder,100,&catch_size);
			/// if the module not registered, we expect false on return and the return size same as provided
			TEST_ASSERT_FALSE(res);
			TEST_ASSERT_EQUAL(catch_size,100);
		}
		else
		{
			ExtFlash_PowerUp_Expect();
			ExtFlash_PowerDown_Expect();
			CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
			res = LCS_read_data(i,temp_holder,
					list_to_compare.list_of_module_infos_g[i].module_data_size,&expected_data_size);
			TEST_ASSERT_EQUAL_MEMORY(temp_holder,&payloads[idxs_of_latest_data[i]],expected_data_size);
		}


	}

	erase_sector_on_setup = true;


	// PART 6 - ADD A MODULE - TRIGGER CLEANING, USING READ API VALIDATE THE ALL THE DATA IS READED AS EXPECTED

	LCS_module_header_t new_data =
	{
	        .module_id = 1,
	        .module_data_size = 100,
	        .module_data_crc= 0xAABBCCDD, //  not calculated
	        .module_data_active = 0xFF // Active flag set to 1
	};
	uint8_t new_payload[100];
	for(int i = 0; i < 100; i++)
	{
		new_payload[i] = i;
	}

	SYS_LOG_write_ExpectAnyArgs();
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);
	SYS_LOG_write_ExpectAnyArgs();

	CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	CRC16_kermit_table_ExpectAnyArgsAndReturn(0);

	uint32_t total_size_expected =
			modules_info_list_g.list_of_module_infos_g[1].module_data_size +
			modules_info_list_g.list_of_module_infos_g[2].module_data_size +
			modules_info_list_g.list_of_module_infos_g[3].module_data_size +
			modules_info_list_g.list_of_module_infos_g[4].module_data_size +
			4 * sizeof(LCS_module_header_t);

	res = LCS_save_data(1,new_payload,100);
	TEST_ASSERT_TRUE(res);

	total_size_expected += 100 + sizeof(LCS_module_header_t);


	TEST_ASSERT_EQUAL(4,modules_info_list_g.num_of_active_modules);
	TEST_ASSERT_EQUAL(total_size_expected,modules_info_list_g.last_valid_offset);
	uint32_t offset_of_new_data = modules_info_list_g.list_of_module_infos_g[1].latest_offset + sizeof(LCS_module_header_t);
	TEST_ASSERT_EQUAL_MEMORY(new_payload,&fake_sector[offset_of_new_data],100);

	for(int i = 0; i < LCS_MODULES_TOTAL; i++)
	{
		uint32_t expected_data_size = 0;
		uint8_t temp_holder[128];

		if(i == LCS_MODULE_APP)
		{
			uint8_t catch_size = 0;
			SYS_LOG_write_ExpectAnyArgs();
			bool res = LCS_read_data(LCS_MODULE_APP,temp_holder,100,&catch_size);
			/// if the module not registered, we expect false on return and the return size same as provided
			TEST_ASSERT_FALSE(res);
			TEST_ASSERT_EQUAL(catch_size,100);
		}
		else if(i == LCS_MODULE_ENCODER)
		{
			ExtFlash_PowerUp_Expect();
			ExtFlash_PowerDown_Expect();
			CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
			res = LCS_read_data(i,temp_holder,
					100,&expected_data_size);
			TEST_ASSERT_EQUAL_MEMORY(temp_holder,new_payload,expected_data_size);
		}
		else
		{
			ExtFlash_PowerUp_Expect();
			ExtFlash_PowerDown_Expect();
			CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
			res = LCS_read_data(i,temp_holder,
					modules_info_list_g.list_of_module_infos_g[i].module_data_size,&expected_data_size);
			TEST_ASSERT_EQUAL_MEMORY(temp_holder,&payloads[idxs_of_latest_data[i]],expected_data_size);
		}
	}

	// PART 7 - RESET AFTER A CLEANING, USING READ API VALIDATE THE ALL THE DATA IS READED AS EXPECTED
	memcpy(&list_to_compare,&modules_info_list_g,sizeof(modules_info_list_g));
	erase_sector_on_setup = false;
	setUp();
	CRC16_kermit_table_IgnoreAndReturn(0xAABB);
	list_to_compare.validation_crc = 0xAABB;
	ExtFlash_PowerUp_Expect();
	ExtFlash_PowerDown_Expect();
	SYS_LOG_write_Ignore();
	res = LCS_init();
	TEST_ASSERT_TRUE(res);
	TEST_ASSERT_EQUAL_MEMORY(&list_to_compare,&modules_info_list_g,sizeof(modules_info_list_g));
	TEST_ASSERT_EQUAL_MEMORY(new_payload,&fake_sector[offset_of_new_data],100);
	CRC16_kermit_table_StopIgnore();
	for(int i = 0; i < LCS_MODULES_TOTAL; i++)
	{
		uint32_t expected_data_size = 0;
		uint8_t temp_holder[128];

		if(i == LCS_MODULE_APP)
		{
			uint8_t catch_size = 0;
			SYS_LOG_write_ExpectAnyArgs();
			bool res = LCS_read_data(LCS_MODULE_APP,temp_holder,100,&catch_size);
			/// if the module not registered, we expect false on return and the return size same as provided
			TEST_ASSERT_FALSE(res);
			TEST_ASSERT_EQUAL(catch_size,100);
		}
		else if(i == LCS_MODULE_ENCODER)
		{
			ExtFlash_PowerUp_Expect();
			ExtFlash_PowerDown_Expect();
			CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
			res = LCS_read_data(i,temp_holder,
					100,&expected_data_size);
			TEST_ASSERT_EQUAL_MEMORY(temp_holder,new_payload,expected_data_size);
		}
		else
		{
			ExtFlash_PowerUp_Expect();
			ExtFlash_PowerDown_Expect();
			CRC16_kermit_table_ExpectAnyArgsAndReturn(0xAABB);
			res = LCS_read_data(i,temp_holder,
					modules_info_list_g.list_of_module_infos_g[i].module_data_size,&expected_data_size);
			TEST_ASSERT_EQUAL_MEMORY(temp_holder,&payloads[idxs_of_latest_data[i]],expected_data_size);
		}
	}

	erase_sector_on_setup = true;


	// Free memory
	free(headers);
	free_payloads(payloads, total_writings);

	    return 0;

}


#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>



//#define FILE_PATH "C:\\Users\\ivanl\\STM32CubeIDE\\workspace_1.16.0\\FW_CATM_2\\Cmn\\Utests\\lcs_cmn\\data.txt"  // Update with actual path to your txt file
#define FILE_PATH "C:\\Users\\ivanl\\STM32CubeIDE\\workspace_1.16.0\\FW_CATM_2\\Cmn\\Utests\\lcs_cmn\\new.txt"  // Update with actual path to your txt file

// Helper function to convert a hex character pair (e.g., "3F") into a byte
uint8_t hex_to_byte(const char* hex) {
    return (uint8_t)((isdigit(hex[0]) ? hex[0] - '0' : toupper(hex[0]) - 'A' + 10) * 16 +
                     (isdigit(hex[1]) ? hex[1] - '0' : toupper(hex[1]) - 'A' + 10));
}


void NVDS_array(void)
{
	FILE *file = fopen(FILE_PATH, "r");
	TEST_ASSERT_NOT_NULL(file);

	 // Dynamically allocate memory for reading hex values into binary format
	uint8_t *buffer = NULL;
	size_t buffer_size = 0;
	char hex_pair[3] = {0};  // To store two hex characters at a time

	    // Parse the text file and convert hex values into binary format
	    while (fscanf(file, "%2s", hex_pair) == 1) {
	        buffer = realloc(buffer, buffer_size + 1);
	        if (!buffer) {
	            fclose(file);
	        	TEST_FAIL();
	        }
	        buffer[buffer_size++] = hex_to_byte(hex_pair);
	    }
	    fclose(file);

	    size_t offset = 0;
	    size_t num_records = 0;

	    // Count the number of records
	    while (offset < buffer_size) {
	        if (offset + sizeof(LCS_module_header_t) > buffer_size) break;


	        LCS_module_header_t *header = (LCS_module_header_t *)(buffer + offset);
			if(header->module_id >= LCS_MODULES_TOTAL || header->module_data_crc== 0xFFFFFFFF || header->module_data_size > 118)
			{
				/// if we are here, the data is invalid - we cant jump futher and return what we already found.
				break;
			}

	        offset += sizeof(LCS_module_header_t) + header->module_data_size;
	        num_records++;
	    }

	    // Allocate memory for the array of LCS_module_record_t
	        LCS_module_record_t *records = (LCS_module_record_t *)malloc(num_records * sizeof(LCS_module_record_t));
	        if (!records) {
	            fclose(file);
	        	TEST_FAIL();
	        }

	        // Parse data into the array of structures
	        offset = 0;
	        size_t record_index = 0;
	        while (offset < buffer_size && record_index < num_records) {
	            LCS_module_record_t *record = &records[record_index];

	            // Parse the header
	            record->header = *(LCS_module_header_t *)(buffer + offset);
	            offset += sizeof(LCS_module_header_t);

	            // Allocate and copy module data if size > 0
	            if (record->header.module_data_size > 0) {
	                record->pdata = (uint8_t *)malloc(record->header.module_data_size);
	                if (!record->pdata) {
	                    perror("Memory allocation failed for pdata");
	                    // Free already allocated pdata
	                    for (size_t i = 0; i < record_index; ++i) free(records[i].pdata);
	                    free(records);
	                    free(buffer);
	    	        	TEST_FAIL();
	                }
	                memcpy(record->pdata, buffer + offset, record->header.module_data_size);
	            } else {
	                record->pdata = NULL;
	            }
	            offset += record->header.module_data_size;
	            record_index++;
	        }

	        free(buffer);

	        // At this point, `records` contains all parsed data
	        // You can process it as needed
	        for (size_t i = 0; i < num_records; i++) {
	            printf("Record %zu:\n", i);
	            printf("  Module ID: %d\n", records[i].header.module_id);
	            printf("  Data Size: %u\n", records[i].header.module_data_size);
	            printf("  : %u\n", records[i].header.module_data_crc);
	            printf("  Active: %u\n", records[i].header.module_data_active);

	            if (records[i].pdata) {
	                printf("  Data: ");
	                for (uint32_t j = 0; j < records[i].header.module_data_size; j++) {
	                    printf("%02X ", records[i].pdata[j]);
	                }
	                printf("\n");
	            }
	        }

	        // Free allocated memory
	        for (size_t i = 0; i < num_records; i++) {
	            free(records[i].pdata);
	        }
	        free(records);



}
