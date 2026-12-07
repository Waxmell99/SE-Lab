// Copyright 2026 SE-Lab Second-Hand Trading System
// Formal verification translation model for ESBMC v8.8.0 (Section 2.1.3).
// Translates key C++17 modules of lab4/project into self-contained C verification
// harnesses preserving exact control-flow, memory lifecycle, pointer checks, and arithmetic.

#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern int nondet_int(void);
extern unsigned int nondet_uint(void);
extern char nondet_char(void);
extern _Bool nondet_bool(void);

// ---------------------------------------------------------------------------
// 1. Model of src/common/security.cc :: ParseBatchCommandPacket
//    - Line 247: CWE-415 Double Free on "ABORT:" control packet
//    - Line 256: CWE-121 Stack Buffer Overflow when tag_len >= 24
// ---------------------------------------------------------------------------
typedef struct {
  int valid;
  char tag[24];
} BatchPacketModel;

BatchPacketModel model_parse_batch_packet(const char* raw_packet, size_t len) {
  BatchPacketModel pkt;
  pkt.valid = 0;
  pkt.tag[0] = '\0';
  if (len == 0) {
    return pkt;
  }

  char* work_buf = (char*)malloc(len + 1);
  if (work_buf == NULL) {
    return pkt;
  }
  memcpy(work_buf, raw_packet, len + 1);

  if (len >= 6 && strncmp(raw_packet, "ABORT:", 6) == 0) {
    // Defect I2 (CWE-415): frees work_buf early without returning or nulling pointer
    free(work_buf);
    pkt.valid = 0;
  } else if (len >= 5 && strncmp(raw_packet, "CMD|", 4) == 0) {
    size_t sep = 0;
    for (size_t i = 4; i < len; ++i) {
      if (raw_packet[i] == '|') {
        sep = i;
        break;
      }
    }
    if (sep >= 4) {
      size_t tag_len = sep - 4;
      // Defect I4 (CWE-121): stack buffer tag_buf[24] written without upper-bound check
      char tag_buf[24];
      for (size_t k = 0; k < tag_len; ++k) {
        tag_buf[k] = work_buf[4 + k];
      }
      tag_buf[tag_len] = '\0';
      pkt.valid = 1;
    }
  }

  free(work_buf);
  return pkt;
}

void verify_double_free(void) {
  char input[9] = {'A', 'B', 'O', 'R', 'T', ':', 'X', '1', '\0'};
  input[6] = nondet_char();
  __ESBMC_assume(input[6] != '\0');
  model_parse_batch_packet(input, 8);
}

void verify_tag_overflow(void) {
  char input[36];
  input[0] = 'C';
  input[1] = 'M';
  input[2] = 'D';
  input[3] = '|';
  unsigned int tag_len = nondet_uint();
  __ESBMC_assume(tag_len >= 1 && tag_len <= 28);
  for (unsigned int i = 0; i < 28; ++i) {
    input[4 + i] = (i < tag_len) ? 'A' : '|';
  }
  input[32] = '|';
  input[33] = 'O';
  input[34] = 'K';
  input[35] = '\0';
  model_parse_batch_packet(input, 35);
}

// ---------------------------------------------------------------------------
// 2. Model of src/service/platform_service.cc :: LogService::ExportLogsCsv
//    - Line 165: CWE-401 Memory Leak when opening output_path fails
// ---------------------------------------------------------------------------
int model_export_logs_csv(int is_admin, _Bool file_open_succeeds) {
  if (!is_admin) {
    return -1;
  }
  char* header_buf = (char*)malloc(256);
  if (header_buf == NULL) {
    return -2;
  }
  header_buf[0] = 'I';
  header_buf[1] = 'D';
  header_buf[2] = '\0';

  if (!file_open_succeeds) {
    // Defect I1 (CWE-401): early return forgets to free(header_buf)
    return -3;
  }

  free(header_buf);
  return 0;
}

void verify_export_csv_memleak(void) {
  _Bool open_ok = nondet_bool();
  model_export_logs_csv(1, open_ok);
}

// ---------------------------------------------------------------------------
// 3. Model of src/service/reservation_service.cc :: FormatSellerContactCard
//    - Line 572: CWE-476 NULL Pointer Dereference before viewer == NULL check
// ---------------------------------------------------------------------------
enum { ROLE_GUEST = 0, ROLE_BUYER = 1, ROLE_ADMIN = 2 };

typedef struct {
  int64_t id;
  int role;
} UserModel;

int model_format_seller_contact_card(const UserModel* viewer) {
  // Defect I3 (CWE-476): dereferences viewer->role prior to checking viewer == NULL
  int is_admin = (viewer->role == ROLE_ADMIN);
  if (viewer == NULL) {
    return 0;
  }
  return is_admin ? 2 : 1;
}

void verify_contact_card_null_deref(void) {
  UserModel u = {101, ROLE_BUYER};
  _Bool is_guest_null = nondet_bool();
  const UserModel* viewer = is_guest_null ? NULL : &u;
  model_format_seller_contact_card(viewer);
}

// ---------------------------------------------------------------------------
// 4. Model of src/repository/repositories.cc :: GoodsRepository::Search
//    - Line 568: CWE-190 Signed Integer Overflow in (page - 1) * page_size
// ---------------------------------------------------------------------------
int model_compute_search_offset(int query_page, int query_page_size) {
  int page = query_page < 1 ? 1 : query_page;
  int page_size = query_page_size < 1 ? 20 : query_page_size;
  // Native Defect N1 (CWE-190): 32-bit signed multiplication can overflow
  int offset = (page - 1) * page_size;
  return offset;
}

void verify_search_pagination_overflow(void) {
  int p = nondet_int();
  int ps = nondet_int();
  __ESBMC_assume(ps >= 1 && ps <= 100);
  __ESBMC_assume(p >= 1);
  int offset = model_compute_search_offset(p, ps);
  assert(offset >= 0);
}

// ---------------------------------------------------------------------------
// 5. False Positive Demonstrations in ESBMC Bounded Model Checking
//    - FP-1: Fixed 64-round loop in src/common/security.cc :: Sha256Hex fails
//            unwinding assertion when verified with default small --unwind 16.
//    - FP-2: Isolated member check on src/service/reservation_service.cc ::
//            CanViewSellerPhone without AppContext non-null DI invariant.
// ---------------------------------------------------------------------------
uint32_t fp_sha256_compression_loop(uint32_t seed) {
  uint32_t acc = seed;
  for (int i = 0; i < 64; ++i) {
    acc = (acc << 1) ^ (uint32_t)i;
  }
  return acc;
}

void verify_fp_sha256_unwind(void) {
  uint32_t s = nondet_uint();
  fp_sha256_compression_loop(s);
}

typedef struct {
  int* goods_repo_handle;
  int* reservation_repo_handle;
} ReservationServiceModel;

int fp_can_view_seller_phone_isolated(const ReservationServiceModel* svc,
                                      const UserModel* viewer) {
  if (viewer == NULL || viewer->role == ROLE_GUEST) {
    return 0;
  }
  if (viewer->role == ROLE_ADMIN) {
    return 1;
  }
  // In actual C++ AppContext::Initialize(), goods_repo_ is guaranteed non-null;
  // without class-invariant assumption, isolated BMC reports spurious NULL deref.
  int seller_id = *(svc->goods_repo_handle);
  return seller_id == (int)viewer->id;
}

void verify_fp_isolated_di_pointer(void) {
  ReservationServiceModel svc;
  svc.goods_repo_handle = nondet_bool() ? NULL : (int*)&svc;
  UserModel buyer = {2, ROLE_BUYER};
  fp_can_view_seller_phone_isolated(&svc, &buyer);
}
