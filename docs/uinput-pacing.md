# Module Bộ phát Phím ảo và Nhịp thời gian (Uinput & Pacing)

Thư mục: [src/core/platform/](../src/core/platform/)

File chính: [uinput.h](../src/core/platform/uinput.h), [uinput.cpp](../src/core/platform/uinput.cpp)

Module Uinput cung cấp khả năng phát các sự kiện phím mức nhân Linux (kernel input event) trực tiếp thông qua thiết bị `/dev/uinput`. Đây là cứu cánh quan trọng nhất để vượt qua các hạn chế và lỗi của giao thức Wayland text-input trên nhiều ứng dụng phức tạp.

---

## 1. Khởi tạo Thiết bị Phần cứng Ảo

Trong `init_direct_uinput()`:

- Mở thiết bị `/dev/uinput`.
- Đăng ký các mã phím phần cứng cần thiết: `KEY_BACKSPACE`, `KEY_LEFTSHIFT`, `KEY_LEFT`, `KEY_DELETE`.
- Thiết lập thông số thiết bị ảo mang tên `Clak-Uinput`.
- Tạo thiết bị thông qua `ioctl(UI_DEV_CREATE)`.

---

## 2. Kỹ thuật Điều tiết Nhịp (Pacing)

Khi bật adaptive, Fcitx5 và IBus dùng chung [bộ điều tiết](../src/core/ime/adaptive_pacing.cpp) và [cơ chế chờ phản hồi](../src/core/platform/echo_window.h) cho cả uinput và XTest. Clak vẫn gõ trực tiếp. Không có preedit.

1. Mỗi ô nhập xử lý một lượt thay chữ tại một thời điểm. Các phím gõ tiếp được giữ theo thứ tự. Khi có thể, engine gộp các thay đổi lên phần chữ đang chờ chèn.
2. Luồng phát phím xóa cho phép tối đa hai phím chưa nhận phản hồi lúc bắt đầu. Khi phản hồi nhanh, giới hạn tăng lên bốn. Khi phản hồi chậm hoặc lượt trước bị quá hạn, giới hạn giảm xuống một. Luồng nhận phím không chờ phản hồi.
3. Clak giữ khoảng cách giữa các phím xóa và thời gian chờ tối thiểu trước phím chốt theo cấu hình của ứng dụng. Luồng phát chỉ gửi phím chốt khi đã nhận đủ phản hồi của các phím xóa. Frontend chặn phím chốt để nó không xóa thêm chữ.
4. Hết hạn mà chưa nhận đủ phản hồi, Clak hủy lượt thay chữ và chuyển tiếp các phím đã gõ trong khi chờ. Clak không phát lại phím xóa bị mất phản hồi. Khi chuyển ô nhập, Clak bỏ hàng đợi của ô cũ để tránh chèn chữ nhầm chỗ.

### Kiểm tra kết quả trong ô nhập

Khi bật adaptive, Clak dùng mức trễ đã đặt làm điểm khởi đầu. Nếu ô nhập cung cấp văn bản quanh con trỏ, Clak dự đoán từ và vị trí con trỏ sau khi thay chữ. Ở lần gõ kế tiếp, Clak đối chiếu hai giá trị này trước khi quyết định giảm thời gian chờ. Bộ điều tiết chỉ giữ mã băm của các từ dự đoán và vị trí con trỏ trong bộ nhớ. Các giá trị này không được ghi vào log.

- Cứ hai lần khớp, Clak có thể giảm thêm 1 ms thời gian chờ sau khi xóa. Khoảng cách giữa các phím Backspace chỉ giảm theo số lần xác nhận thay đúng từ hai ký tự trở lên. Mức giảm tối đa là một nửa giá trị khởi điểm, làm tròn xuống.
- Khi ô nhập trả về dữ liệu cũ, con trỏ chuyển chỗ, phản hồi chậm hoặc có phím đang chờ gộp, Clak bỏ mức giảm. Nếu cả chữ cũ và chữ mới xuất hiện liền nhau đúng vị trí dự đoán khi thao tác xóa bị bỏ qua, Clak tăng thời gian chờ và ngừng tích lũy lần khớp trong 4 giây.
- Chuyển ô nhập hoặc quá 2 giây kể từ lượt thay gần nhất sẽ xóa chuỗi khớp. Khi không đọc được nội dung, Clak giữ cơ chế điều tiết theo phản hồi phím và không giảm dưới mức khởi điểm.
- Trong dòng `[BROWSER]`, `verified` đếm các lần khớp dùng để điều chỉnh độ trễ, tối đa 32 lần. `pre_ms`, `gap_ms` và `delay_ms` là các khoảng chờ thực tế đã chọn cho lượt phát phím.

### Thời hạn chờ

Clak tính riêng thời gian dự kiến phát phím và phần dự phòng. Lúc đầu phần dự phòng là 250 ms. Sau đó mỗi nhóm ứng dụng tự điều chỉnh theo độ trễ và mức dao động của phản hồi, cộng thêm hai lần thời gian khứ hồi của phím chốt. Phần dự phòng tăng sau mỗi lần hết hạn và giảm dần sau khi nhận lại phản hồi. Thời hạn toàn lượt tối đa là 1 giây, hoặc 250 ms khi Fcitx5 xử lý vùng chọn. Đây là giới hạn an toàn. Khi đã nhận đủ phản hồi, Clak không đợi tới mốc này.

Nhóm Claude và Google Docs học riêng. Thanh địa chỉ vẫn ưu tiên cấu hình dành cho gợi ý tự động. Tắt adaptive hoặc dùng chế độ `CLAK_SIMPLE_BACKOFF` sẽ giữ cách phát theo thời gian cố định cho từng lượt.

Phản hồi chỉ xác nhận phím đã quay lại frontend. Clak không đọc được nội dung cuối cùng trên các ô vẽ bằng Canvas. Backspace vật lý và phím do uinput phát có thể trùng mã, nên vẫn có khả năng nhầm khi cả hai tới cùng lúc.

---

## 3. Tại sao Gecko, Terminal và Họ VSCode Cần Uinput?

1. **Gecko / Zen Browser**:
    - Kiến trúc `libxul.so` của Gecko xử lý `delete_surrounding_text` bất đồng bộ chậm hơn nhịp gõ của người dùng. Dữ liệu ngữ cảnh trả về cho IME thường xuyên bị trễ (stale). Sử dụng Uinput phím cứng khiến Gecko xử lý xóa ở tầng cấp thấp, hoàn toàn tương thích và không bị lỗi
2. **Terminal Native (Kitty / Ghostty / Alacritty)**:
    - Các terminal trên Wayland thường bỏ qua lệnh xóa ngữ cảnh phức tạp của IME để bảo vệ buffer dòng lệnh. Khi nhận phím xóa từ Uinput, terminal coi đây là phím vật lý thực thụ và xử lý ngay tức khắc
3. **Họ VSCode (Antigravity IDE / VSCode / Cursor / Windsurf)**:
    - Terminal tích hợp bên trong IDE chạy bằng thư viện JavaScript `xterm.js` trên nền Web DOM / Canvas. `xterm.js` hoàn toàn bỏ qua lệnh `delete_surrounding_text` của Wayland. Chuyển sang Uinput với pacing 15ms/4ms giúp bash/zsh trong terminal tích hợp xóa và chèn ký tự chuẩn xác 100%, không bị lỗi lặp chữ `irỉ` hay `ỉi`
4. **Chèn con trỏ giữa từ trên Web Browser**:
    - Khi con trỏ chuột cắm vào giữa các từ có sẵn trong văn bản trên trình duyệt web, giao thức Wayland `delete_surrounding_text` dễ bị lỗi lệch offset của Blink. Tự động chuyển sang Uinput giúp xóa lùi và thay thế chính xác mà không làm hỏng văn bản xung quanh

## 4. Thử Virtual Keyboard trên Hyprland với Fcitx5

Khi chạy Fcitx5 trực tiếp, dùng `CLAK_WAYLAND_VK=1 just restart` để bật cho lần chạy này. Dùng `just restart` để quay lại mặc định nếu biến chưa được đặt trong môi trường. Có thể bỏ hẳn phần này khi biên dịch bằng `-DCLAK_WAYLAND_VK=OFF`.

Trong ngữ cảnh `wayland_v2` đang có focus, Clak có thể thay một lượt uinput bằng chuỗi Backspace và phím chữ trên cùng bàn phím ảo. Ví dụ, khi gõ `aa`, Clak gửi Backspace rồi gửi phím mang ký tự `â`. Đường này dùng kết nối Wayland của Fcitx5, không cần quyền mở `/dev/uinput` và không dùng preedit. Khi bật log, tìm `layer=wayland-vk` để biết lượt nào thực sự dùng đường này.

Clak kiểm tra cả chuỗi với bảng phím cố định trước khi xóa. Nếu bảng phím chưa sẵn sàng, có vùng chọn, đang xử lý gợi ý địa chỉ hoặc gặp ký tự ngoài bảng, Clak giữ cách xử lý cũ. Đường dự phòng vẫn có thể dùng uinput. Ứng dụng nhận từng phím riêng và có thể bỏ qua bảng phím. Clak không gửi lại sau khi đã phát phím để tránh xóa hoặc chèn hai lần.
