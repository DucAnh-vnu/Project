# sbpipe

Driver character device `sbpipe`, phát triển từ `simplebuf`: hai thiết bị
`/dev/sbpipe0` và `/dev/sbpipe1`, mỗi thiết bị là một ring buffer hoạt động như pipe
(nhiều tiến trình ghi và đọc đồng thời, hỗ trợ `O_NONBLOCK`, `poll()`, tín hiệu).

## Các file

| File | Nội dung |
|---|---|
| `sbpipe.c` | Mã nguồn driver |
| `Makefile` | Biên dịch module `sbpipe.ko` |
| `sbpipe_test.c` | Bộ test case (T01–T17), chương trình C chạy ở user space |
| `run_tests.sh` | Script chạy toàn bộ bộ test (cũng chạy T15 và T18) |
| `README.md` | File này |

## Môi trường

- Máy ảo Ubuntu (x86-64) trên VirtualBox, Linux 7.0 

## Chạy bộ test

Chạy toàn bộ bằng một lệnh:

```sh
sudo ./run_tests.sh
```

Script thực hiện:

1. Biên dịch `sbpipe_test.c`
2. Nạp module bằng `insmod`
3. Chạy tất cả test case (T01–T17), trong đó T17 là stress test 4 tiến trình ghi
   và 4 tiến trình đọc, chạy **60 giây**
4. Chạy T15: `rmmod` khi còn file mở phải bị từ chối, sau khi đóng thì gỡ được
5. Chạy T18: kiểm tra `dmesg` không có `BUG`, `WARNING`, `Oops`
6. Gỡ module

Mỗi test case in một dòng `PASS` hoặc `FAIL` cùng nội dung đã kiểm tra.

Chạy nhanh khi đang phát triển (stress 5 giây):

```sh
sudo DUR=5 ./run_tests.sh
```

### File kết quả

| File | Nội dung |
|---|---|
| `test_run.log` | Toàn bộ kết quả của lần chạy (bằng chứng cho từng test case) |
| `dmesg_run.log` | Nội dung `dmesg` của lần chạy (bằng chứng cho T18) |



## Danh sách test case

| Mã | Nội dung |
|---|---|
| T01, T02 | `read()` khi có dữ liệu |
| T03 | `read()` khi buffer rỗng, còn tiến trình ghi: ngủ |
| T04, T05 | `read()` khi buffer rỗng, không còn tiến trình ghi: trả về 0 |
| T06 | `write()` khi còn chỗ trống |
| T07 | `write()` khi buffer đầy: ngủ |
| T09, T10 | `O_NONBLOCK`: `-EAGAIN` |
| T11 | Nhận tín hiệu khi đang ngủ: `EINTR` |
| T12 | Con trỏ user không hợp lệ: `-EFAULT`, buffer không đổi |
| T13 | `poll()` |
| T14 | `lseek()` trả về `ESPIPE` |
| T15 | `rmmod` khi còn file mở (trong `run_tests.sh`) |
| T16 | Hai thiết bị không dùng chung trạng thái |
| T17 | Stress test: ghi tối đa 64 byte không xen kẽ, mỗi byte đọc đúng một lần |
| T18 | `dmesg` không có oops, BUG, WARNING (trong `run_tests.sh`) |
