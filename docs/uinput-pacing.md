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

Trên Fcitx5, các ô soạn web dùng chung thông số khởi đầu khi cần uinput. Clak điều chỉnh theo phản hồi của ngữ cảnh nhập. IBus vẫn giữ nhóm Claude và Google Docs riêng. Thanh địa chỉ vẫn ưu tiên cấu hình dành cho gợi ý tự động. Tắt adaptive hoặc dùng chế độ `CLAK_SIMPLE_BACKOFF` sẽ giữ cách phát theo thời gian cố định cho từng lượt.

Phản hồi chỉ xác nhận phím đã quay lại frontend. Clak không đọc được nội dung cuối cùng trên các ô vẽ bằng Canvas. Backspace vật lý và phím do uinput phát có thể trùng mã, nên vẫn có khả năng nhầm khi cả hai tới cùng lúc.

---

## 3. Chọn cách thay chữ trên Fcitx5

[EditField](../src/frontends/fcitx5/edit_route.h) chọn đường gửi trước khi engine xử lý phím. Trong chế độ tự động, các ô nhập thông thường có bàn phím ảo Wayland sẵn sàng dùng chung một quy tắc, kể cả khi tiêu đề tab thay đổi. Các trường hợp cần xử lý riêng gồm vùng chọn, gợi ý tự động, phím tắt, trường nhạy cảm và ứng dụng có giao thức xóa riêng. Khi giữ Backspace trong trình duyệt, Clak chuyển tiếp phím để tránh trùng mã phím trên cùng seat.

Khi không có bàn phím ảo phù hợp, Clak xét khả năng sửa trực tiếp văn bản quanh con trỏ, phản hồi của các lần sửa trước và cấu hình thủ công. Một số trình soạn báo có hỗ trợ nhưng bỏ qua lệnh xóa. Đường dự phòng giữ gợi ý tương thích cho các trường hợp đã biết này. Nếu cần uinput, [prepareUinput](../src/frontends/fcitx5/uinput_timing.cpp) mới tính nhịp phát và đăng ký kết quả cần đối chiếu. Một chữ thường hoặc dấu cách tiếp theo cũng có thể xác nhận lượt thay trước.

## 4. Virtual Keyboard trên Wayland với Fcitx5

> **Thay đổi khi nâng cấp lên v0.11.0**
> Với các ô nhập Wayland đủ điều kiện ở chế độ tự động, Clak ưu tiên bàn phím ảo (WVK) để gửi cả phím xóa và chữ thay thế. Nếu ứng dụng phụ thuộc vào cách xử lý của v0.10.x, hãy đặt `CLAK_WAYLAND_VK=0` trong môi trường khởi chạy Fcitx5 rồi khởi động lại Fcitx5. Bỏ biến này và khởi động lại để bật lại lựa chọn tự động. Thiết lập này không ảnh hưởng đến IBus.

WVK là giao thức gửi phím của compositor. Không cần cài thêm bàn phím ảo. Clak hiện chạy dưới dạng addon Fcitx5 để nhận phím vật lý, quản lý focus, theo dõi con trỏ và nhận phản hồi văn bản. Trên đường này không cần khởi động thêm IBus. Một frontend độc lập sẽ phải tự xử lý những việc đó qua [input-method-v2](https://wayland.app/protocols/input-method-unstable-v2).

Clak tự bật khi kết nối Wayland của Fcitx5 cung cấp cả `zwp_virtual_keyboard_manager_v1` và `zwp_input_method_manager_v2` với một seat. Đã thử trên Hyprland. Trên compositor khác, việc công bố giao thức chưa đảm bảo ứng dụng xử lý đúng bảng phím. Khi chạy Fcitx5 trực tiếp, dùng `CLAK_WAYLAND_VK=0 just restart` để tắt cho lần chạy này và `just restart` để trở lại mặc định. Có thể bỏ phần này khi biên dịch bằng `-DCLAK_WAYLAND_VK=OFF`.

Trong ngữ cảnh `wayland_v2` đang có focus, Clak ưu tiên phát Backspace và phím chữ trên cùng bàn phím ảo cho lượt thay đủ điều kiện. Ví dụ, khi gõ `aa`, Clak gửi Backspace rồi gửi phím mang ký tự `â`. Đường này dùng kết nối Wayland của Fcitx5, không cần quyền mở `/dev/uinput` và không dùng preedit. Khi bật log, tìm `layer=wayland-vk` để biết lượt nào thực sự dùng đường này.

Clak kiểm tra cả chuỗi với bảng phím cố định trước khi xóa. Nếu bảng phím chưa sẵn sàng, có vùng chọn, đang xử lý gợi ý địa chỉ hoặc gặp ký tự ngoài bảng, Clak giữ cách xử lý cũ. Đường dự phòng vẫn có thể dùng uinput. Ứng dụng nhận từng phím riêng và có thể bỏ qua bảng phím. Clak không gửi lại sau khi đã phát phím để tránh xóa hoặc chèn hai lần.

Ở thanh địa chỉ, Clak chỉ thử bàn phím ảo nếu con trỏ ở cuối, không có vùng chọn và phần đuôi hiển thị khớp chính xác với đoạn cần xóa. Gợi ý ẩn của Ardia vẫn dùng cách xử lý cũ.

### Hàng đợi chung cho WVK và sửa văn bản quanh con trỏ

Mỗi ngữ cảnh nhập có một [hàng đợi](../src/frontends/fcitx5/edit_scheduler.cpp). Phím đến trong khi chờ được phát lại theo thứ tự qua cùng hàm xử lý phím. Nếu một phím tạo lượt thay mới, hàng đợi chờ phản hồi của lượt mới. Backspace ở đầu ô chỉ đặt lại từ đang gõ và giữ các phím đã nhận sau nó. Các lượt uinput đang chờ phím chốt vẫn dùng bộ đệm trong engine Rust.

### Phản hồi của ô nhập trên WVK

Khi hai bàn phím dùng chung mã evdev, ứng dụng có thể chỉ nhận lần nhả của phím ảo nếu phím vật lý vẫn đang được giữ. Trên Hyprland, hiện tượng này từng làm mất `ọ` khi giữ `N` rồi nhấn `J` trong `chonj`. Tăng thời gian chờ sau khi gửi không khôi phục được lần nhấn đã mất.

Bảng phím WVK dùng 24 mã dấu câu và bàn phím số phụ, tránh toàn bộ phím chữ và hàng số chính. Mỗi mã có bốn nhóm XKB, mỗi nhóm có hai mức chọn bằng Mod3. Clak đưa nhóm và Mod3 về 0 cuối mỗi lần gửi. Cách này vẫn có thể trùng mã nếu người dùng giữ một trong các phím dấu câu hoặc số phụ đó.

Bản thử nghiệm trước tham khảo ba chế độ trong [TypeMode của vi-ime](https://github.com/nhanth87/vi-ime/blob/f4dd5b5c44d2399330ef7bb7fa97a9de94fee2fb/crates/vi-daemon/src/wayland/viet_typer.rs#L207-L221). Hiện Clak tính thời điểm gửi từng nhóm phím từ phản hồi của ô nhập. Những ô thông thường đủ điều kiện dùng WVK bỏ qua các quy tắc sửa lỗi dành cho ứng dụng và website cũ. Cấu hình do người dùng ép, giao thức xóa riêng, gợi ý địa chỉ và vùng chọn vẫn có kiểm tra riêng.

Mỗi lần chuyển focus, cả ba khoảng nghỉ trở về 0. [Bộ phát WVK](../src/frontends/fcitx5/wayland_keyboard.cpp) gom các phím liền nhau cho đến điểm cần nghỉ và yêu cầu đồng bộ một lần ở cuối lượt. Callback `wl_display_sync` chỉ xác nhận compositor đã xử lý các yêu cầu trước đó. Clak còn kiểm tra chữ trước con trỏ và vị trí con trỏ. Nếu ô nhập báo khớp trong 4 ms đầu và chưa có phím chờ, Clak kiểm tra lại ở mốc 4 ms.

| Dữ liệu sau thời gian chờ | Khoảng nghỉ tăng cho lượt tiếp theo |
|---|---|
| Chữ cũ còn nguyên và chữ mới đã chèn | Sau khi xóa (`replace_us`), thêm cả giữa các Backspace (`erase_us`) nếu xóa nhiều ký tự |
| Đã xóa nhưng thiếu toàn bộ chữ mới hoặc thiếu ký tự đầu | Sau khi xóa (`replace_us`) |
| Thiếu một ký tự ở giữa hoặc cuối phần mới | Giữa các ký tự chèn (`insert_us`) |

Mỗi lỗi đủ bằng chứng tăng khoảng nghỉ liên quan thêm 750 µs, tối đa 2 ms. Mỗi lượt xác nhận đúng giảm 250 µs ở những bước đã dùng. Ví dụ, thay một chữ không giúp đánh giá khoảng nghỉ giữa hai chữ. Với chuỗi dài, Clak chia nhóm để tổng thời gian nghỉ đặt trước không vượt 2 ms mỗi bước và 6 ms cả lượt. Độ trễ thực tế còn phụ thuộc vào hệ thống.

Khi ô nhập xác nhận đúng, Clak lấy thời gian phản hồi cộng 2 ms làm mục tiêu cho hạn chờ. Hạn chờ tăng ngay khi mục tiêu cao hơn và giảm một phần tư chênh lệch khi mục tiêu thấp hơn. Ô nhập phản hồi chậm nhưng đúng không làm giãn phím.

Clak kiểm tra lại sau tối đa 2 ms mỗi lượt. Thời gian chờ phản hồi của ô nhập tính từ lúc gửi phím cuối, khởi đầu ở 12 ms và điều chỉnh trong khoảng 6–20 ms. Khi không có dữ liệu đối chiếu hoặc ô nhập liên tục im lặng hay trả dữ liệu cũ, Clak dùng 8 ms. Khi dữ liệu ban đầu khớp chính xác phần cần xóa và kết quả còn thiếu hoặc dư đúng đoạn dự đoán, Clak cho phép tổng cộng 36 ms để tránh nhầm trạng thái trung gian với lỗi. Các giới hạn này là thời điểm đặt timer, không phải cam kết độ trễ của ứng dụng.

Sau 3 lượt liên tiếp có bằng chứng mất hoặc dư chữ, nếu có thiết bị uinput sẵn sàng, 3 lượt thay chữ thường tiếp theo đi qua uinput rồi thử lại WVK. Callback đồng bộ trễ riêng lẻ không kích hoạt đường dự phòng. Không phát lại lượt đã gửi. Tắt tùy chọn thích ứng để giữ các khoảng nghỉ ở 0.

Log `[EDIT]` ghi kết quả, ba khoảng nghỉ cho lần sau, thời gian chờ và số lượt dự phòng còn lại. `confirmed` yêu cầu dữ liệu gốc tin cậy, phần trước con trỏ và vị trí mới khớp. `suffix` chỉ khớp phần đuôi. `silent`, `frozen` và `unverified` không đủ kết luận sai chữ. `missing` và `duplicate` mô tả dữ liệu ứng dụng báo ở cuối thời gian chờ.

Khi các chữ cái đến cách nhau dưới 40 ms trên đường WVK, Clak tiếp tục từ đang gõ bằng trạng thái trong engine để tránh dựng lại từ theo dữ liệu cũ. Vùng chọn và thanh địa chỉ vẫn dùng các kiểm tra riêng. Khi gặp phím tắt hay di chuyển con trỏ, Clak xử lý các phím đã nhận trước. Khi mất focus hoặc chuyển sang ô nhạy cảm, Clak hủy hàng đợi. Log `[EDIT] queued` và `[EDIT] resume` cho biết số phím đang chờ.

### Đọc thống kê Fcitx5

Khi bật debug, xem dòng mới nhất của từng backend trong phiên Fcitx5 hiện tại.

```sh
grep -F '[EDIT_STATS]' /tmp/clak.log | awk '{last[$3]=$0} END {for (b in last) print last[b]}'
```

- `edits` đếm lượt thay đã đánh giá. `confirmed_pct` là tỷ lệ xác nhận trên tổng số lượt, làm tròn xuống. `unknown` gồm cả lượt thiếu dữ liệu và lượt bị hủy. Tỷ lệ xác nhận thấp chưa đủ để kết luận sai chữ.
- `mean_confirm_us` là thời gian trung bình từ lúc bắt đầu thay đến khi xác nhận khớp, tính riêng các lượt đã xác nhận. Với WVK, thời gian này gồm cả thời gian phát phím và kiểm tra lại. Các đường khác chỉ quan sát phản hồi đến trước phím tiếp theo trong tối đa 250 ms, không bắt người gõ chờ.
- `mismatch` đếm các sai lệch có bằng chứng trên WVK. Ngoài mất toàn bộ và chèn dư, `partial` cho biết phần thay thiếu đúng một ký tự Unicode, phần trước đoạn xóa vẫn khớp và ô nhập đã báo thay đổi. Clak chờ đủ 36 ms sau phím cuối trước khi kết luận.
- `fallback_edits` đếm lượt được chuyển đến backend dự phòng. `wvk_switches` là tổng số lần bắt đầu dùng uinput tạm thời do scheduler WVK trong cả phiên, ghi lặp lại trên các dòng thống kê. Một lần chuyển có thể gồm ba lượt thay. Khi không có uinput, Clak tiếp tục dùng WVK với các khoảng nghỉ đã học. Các dòng thống kê không chứa chữ đã gõ.

## 5. GNOME Wayland với IBus

Với ô nhập báo được chữ xung quanh, Clak có thể chuyển một lượt uinput sang hai lệnh IBus liên tiếp, xóa đoạn ngay trước con trỏ rồi chèn chữ thay thế. Mutter có thể gom hai lệnh vào cùng một lần cập nhật. Clak không tạo preedit. Log `layer=gnome-surrounding` đánh dấu lượt được chuyển sang cách này.

Clak kiểm tra từng ký tự Unicode cần xóa, yêu cầu vị trí con trỏ thực và bỏ qua vùng chọn, ô nhạy cảm, ứng dụng có cấu hình ép chế độ hoặc trình soạn thảo từng báo sai nhiều lần. Nếu nhận diện được thanh địa chỉ, Clak chỉ thử khi con trỏ ở cuối. Cả hai frontend vẫn có thể mở `/dev/uinput` khi khởi động để chuẩn bị cho các lượt dự phòng.

### Thử nghiệm Ardia trong phiên GNOME

Biến `CLAK_IBUS_ARDIA_TRIAL=1` chỉ bật cho tiến trình IBus đang thử. GNOME Shell có thể không cung cấp tên ứng dụng hoặc loại ô nhập. Vì vậy chế độ này cũng có thể tác động tới các ô nhập khác dùng cùng cấu hình mặc định. Không bật toàn hệ thống.

- Khi không nhận được văn bản xung quanh và Clak vừa chèn một chữ cái, Clak có thể dùng một dấu cách để thay gợi ý ẩn rồi xóa dấu cách cùng phần chữ cũ bằng uinput. Log ghi `clear=1`. Nếu ứng dụng bỏ qua dấu cách thì có nguy cơ xóa thừa một ký tự.
- Khi ứng dụng gửi văn bản xung quanh và không có vùng chọn, Clak thử gửi Backspace bằng IBus rồi chèn chữ sau 20 ms. Log ghi `layer=forward-bs`. Đường này không có xác nhận ứng dụng đã xóa.
